import struct
import sys
import unittest
import zlib
from pathlib import Path
sys.path.insert(0, str(Path(__file__).resolve().parents[1] / 'tools'))
from keymap_history import History
from keymap_trial import TrialError
from manager_access import Action, ManagerAccess
from manager_keymap_trial import ManagerKeymapTrial

DATE = '2026-12-03T00:00:00Z'


def image(usage):
	data = struct.pack('<4sBBHI', b'KCKM', 1, 1, 1, 7) + bytes((usage,0,0,0))
	return data + struct.pack('<I', zlib.crc32(data))


class Device:
	def __init__(self):
		self.sequence = 0
		self.live = image(4)
		self.allowed = True
		self.receipt = 0
		self.result = 1
		self.ops = []
		self.applies = 0
		self.on_apply = None

	def board_id(self):
		return 7

	def info(self):
		return dict(write_allowed=self.allowed, idle=True)

	def dump(self, board):
		assert board == 7
		return self.live

	def apply(self, target):
		self.applies += 1
		self.live = target
		if self.on_apply:
			self.on_apply()

	def exchange(self, packet):
		_, op, _, _, board, token, reserved = struct.unpack('<BBBBIII', packet)
		assert board == 7 and not reserved
		self.ops.append((op, token))
		if op == 9:
			self.receipt = token
			self.result = 1
		assert token == self.receipt
		return packet[:3] + b'\x00' + packet[4:12] + bytes((self.result,0,0,0))


class ManagerTrialTest(unittest.TestCase):
	def setUp(self):
		self.now = 0
		self.connected = True
		self.access = ManagerAccess(lambda action, target: True, clock=lambda: self.now)
		self.access.connection_changed(True)
		self.access.unlock()
		self.device = Device()
		self.manager = ManagerKeymapTrial(self.access, self.device, History(image(4), saved_at=DATE).encode(), lambda: self.connected)
		self.rev = self.manager.stage(image(8), 'Trial', saved_at=DATE)

	def grant(self, target):
		self.access.reauthenticate(Action.SAVE_KEYMAP, target)

	def adopt(self, target):
		return self.manager.adopt(target, clock=lambda: self.now)

	def active(self):
		return History.decode(self.manager.snapshot()).active

	def finish(self):
		self.now += 1
		self.device.result = 2
		return self.manager.poll()

	def test_explicit_grant_and_reuse(self):
		target = self.manager.start(self.rev)
		self.assertEqual(self.device.ops, [])
		self.assertEqual(self.active(), 1)
		with self.assertRaises(PermissionError): self.adopt(target)
		self.grant(target)
		self.assertEqual(self.adopt(target), 'saving')
		with self.assertRaises(TrialError): self.adopt(target)
		self.assertEqual(self.finish(), 'adopted')
		self.assertEqual(self.active(), self.rev)
		next_target = self.manager.start(1)
		self.assertNotEqual(target, next_target)
		with self.assertRaises(TrialError): self.adopt(target)
		self.grant(next_target)
		self.assertEqual(self.adopt(next_target), 'saving')
		self.assertEqual(self.finish(), 'adopted')
		self.assertEqual(self.active(), 1)
		self.assertEqual(self.device.ops, [(9,1),(10,1),(9,2),(10,2)])

	def test_cancel_stale_grant(self):
		target = self.manager.start(self.rev)
		self.grant(target)
		self.manager.cancel()
		with self.assertRaises(TrialError): self.manager.inspect()
		new = self.manager.start(self.rev)
		with self.assertRaises(PermissionError): self.adopt(new)
		self.assertEqual(self.device.ops, [])
		self.assertEqual(self.active(), 1)

	def test_expired_grant(self):
		target = self.manager.start(self.rev)
		self.grant(target)
		self.now = 30
		with self.assertRaises(PermissionError): self.adopt(target)
		self.assertEqual(self.device.ops, [])

	def test_reconnect_same_board(self):
		target = self.manager.start(self.rev)
		self.access.connection_changed(True)
		self.access.unlock()
		self.grant(target)
		for operation in (self.manager.snapshot, self.manager.cancel, lambda: self.adopt(target)):
			with self.assertRaises(PermissionError): operation()
		self.assertEqual(self.device.ops, [])
		self.assertEqual(self.device.applies, 1)

	def test_revoked_during_save(self):
		target = self.manager.start(self.rev)
		self.grant(target)
		self.adopt(target)
		self.access.lock()
		self.assertEqual(self.manager.poll(), 'save-uncertain')
		self.assertEqual(self.device.ops, [(9,1)])
		self.access.unlock()
		with self.assertRaises(PermissionError): self.manager.cancel()

	def test_uncertain_blocks_new_trial(self):
		target = self.manager.start(self.rev)
		self.grant(target)
		self.adopt(target)
		self.manager.stop()
		for operation in (self.manager.inspect, self.manager.cancel, lambda: self.manager.start(1), lambda: self.manager.stage(image(9), 'new')):
			with self.assertRaises(TrialError): operation()
		self.assertEqual(self.device.ops, [(9,1)])
		self.assertEqual(self.active(), 1)

	def test_reentrant_and_staging(self):
		def reenter():
			with self.assertRaises(TrialError): self.manager.cancel()
		self.device.on_apply = reenter
		self.manager.start(self.rev)
		with self.assertRaises(TrialError): self.manager.stage(image(9), 'new')
		self.manager.cancel()
		self.assertEqual(self.device.applies, 2)
		self.assertEqual(self.device.live, image(4))
		self.assertEqual(self.manager.stage(image(9), 'new', saved_at=DATE), 3)

	def test_denied_device_permission(self):
		target = self.manager.start(self.rev)
		self.grant(target)
		self.device.allowed = False
		self.assertEqual(self.adopt(target), 'save-uncertain')
		self.assertEqual(self.device.ops, [])
		self.assertEqual(self.active(), 1)

	def test_disconnect_before_start(self):
		self.connected = False
		with self.assertRaises(PermissionError): self.manager.start(self.rev)
		self.assertEqual(self.device.applies, 0)


if __name__ == '__main__':
	unittest.main()

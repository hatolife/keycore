import struct
import sys
import unittest
from pathlib import Path
sys.path.insert(0, str(Path(__file__).resolve().parents[1] / 'tools'))
from config_client import DeviceStatusError, ProtocolError
from history_diagnostic import BOARD, OP_HISTORY, HistoryDiagnosticClient, decode_diagnostic, estimate_capacity
from manager_access import ManagerAccess


def reply(source=3, history=3, profiles=3, used_history=2, used_profiles=1, ready=1, maximum=10, kib=48, revision=7):
	return bytes((1,OP_HISTORY,1,0,source,history,profiles,used_history,used_profiles,ready,maximum,kib)) + struct.pack('<I',revision)


class Device:
	def __init__(self):
		self.sequence = 0
		self.faulted = False
		self.board = BOARD
		self.response = reply()
		self.packets = []
		self.on_read = None
		self.on_board = None

	def board_id(self):
		if self.on_board:
			self.on_board()
		return self.board

	def exchange(self, packet):
		self.packets.append(packet)
		if self.on_read:
			self.on_read()
		return self.response


class DiagnosticTest(unittest.TestCase):
	def setUp(self):
		self.connected = True
		self.now = 0
		self.access = ManagerAccess(lambda action, target: True, clock=lambda: self.now)
		self.access.connection_changed(True)
		self.access.unlock()
		self.device = Device()
		self.client = HistoryDiagnosticClient(self.device, self.access, lambda: self.connected)

	def test_current_read(self):
		value = self.client.read()
		self.assertEqual((value.source,value.revision,value.history_count,value.profile_count),('current',7,2,1))
		self.assertEqual(self.device.packets, [bytes((1,20,1,0)) + bytes(12)])
		self.assertEqual(value.capacity().minimum_required_bytes, 40960)
		self.assertEqual(value.capacity().fixed_reserved_bytes, 49152)

	def test_sources(self):
		for value in (reply(source=1,used_history=0,used_profiles=0,revision=0),reply(source=2,used_history=0,used_profiles=1,revision=1)):
			self.assertTrue(decode_diagnostic(value).ready)
		for value in (reply(source=0,ready=0,history=255),reply(ready=0)):
			result = decode_diagnostic(value)
			self.assertFalse(result.ready)
			self.assertIsNone(result.revision)
			self.assertIsNone(result.history_count)
			self.assertIsNone(result.capacity())

	def test_invalid_diagnostics(self):
		for value in (reply(source=4),reply(source=0),reply(ready=2),reply(maximum=9),reply(kib=24),reply(profiles=0),reply(history=8),reply(used_history=4),reply(used_profiles=4),reply(source=1),reply(source=2),reply(revision=0),reply(used_profiles=0),reply()[:-1]):
			with self.subTest(value=value):
				with self.assertRaises(ProtocolError): decode_diagnostic(value)

	def test_capacity(self):
		self.assertEqual(estimate_capacity(3,3).minimum_remaining_bytes,8192)
		self.assertTrue(estimate_capacity(7,3).fits)
		self.assertFalse(estimate_capacity(8,3).fits)
		for h,p in ((0,0),(-1,1),(True,1),(1,False),(1,2**32),(1.0,1)):
			with self.assertRaises(ValueError): estimate_capacity(h,p)

	def test_rejected_permission(self):
		self.device.response = bytes((1,20,1,4)) + bytes(12)
		with self.assertRaises(DeviceStatusError): self.client.read()
		self.assertFalse(self.device.faulted)
		self.device.response = bytes((1,20,2,0)) + reply()[4:]
		self.assertTrue(self.client.read().ready)

	def test_malformed_response_stops_client(self):
		for value in (bytes((1,20,2,0))+reply()[4:],bytes((1,20,1,255))+bytes(12),bytes((1,20,1,4,1))+bytes(11),reply(kib=24)):
			with self.subTest(value=value):
				self.setUp()
				self.device.response = value
				with self.assertRaises(ProtocolError): self.client.read()
				self.assertTrue(self.device.faulted)
				with self.assertRaises(ProtocolError): self.client.read()
				self.assertEqual(len(self.device.packets),1)

	def test_wrong_board(self):
		self.device.board = 0x1234
		with self.assertRaises(ProtocolError): self.client.read()
		self.assertEqual(self.device.packets,[])

	def test_epoch_change_before_read(self):
		self.access.connection_changed(True)
		self.access.unlock()
		with self.assertRaises(PermissionError): self.client.read()
		self.assertEqual(self.device.packets,[])

	def test_epoch_change_during_board_check(self):
		self.device.on_board = self.access.lock
		with self.assertRaises(PermissionError): self.client.read()
		self.assertEqual(self.device.packets,[])

	def test_revoked_during_response(self):
		self.device.on_read = self.access.lock
		with self.assertRaises(ProtocolError): self.client.read()
		self.assertTrue(self.device.faulted)
		self.assertEqual(len(self.device.packets),1)

	def test_disconnected_or_expired(self):
		self.connected = False
		with self.assertRaises(PermissionError): self.client.read()
		self.connected = True
		self.now = 300
		with self.assertRaises(PermissionError): self.client.read()
		self.assertEqual(self.device.packets,[])


if __name__ == '__main__':
	unittest.main()

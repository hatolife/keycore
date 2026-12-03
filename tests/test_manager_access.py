from pathlib import Path
import sys
import threading
import unittest
sys.path.insert(0, str(Path(__file__).resolve().parents[1] / 'tools'))
from manager_access import Action, ManagerAccess


class AccessTest(unittest.TestCase):
	def setUp(self):
		self.now = 100
		self.result = True
		self.calls = []
		self.gate = ManagerAccess(self.verify, lambda: self.now)

	def verify(self, action, target):
		self.calls.append((action, target))
		return self.result

	def test_locked_and_local(self):
		for action in Action:
			with self.assertRaises(PermissionError):
				self.gate.admit(action)
		self.gate.unlock()
		self.gate.admit(Action.READ_LOCAL)
		self.gate.admit(Action.EDIT_METADATA)
		with self.assertRaises(PermissionError):
			self.gate.admit(Action.READ_DEVICE)
		with self.assertRaises(PermissionError):
			self.gate.admit('READ_LOCAL')

	def test_failed_provider(self):
		for result in (False, None, 1):
			self.result = result
			with self.assertRaises(PermissionError):
				self.gate.unlock()
			with self.assertRaises(PermissionError):
				self.gate.admit(Action.READ_LOCAL)
		def broken(*args):
			raise RuntimeError('private diagnostic')
		with self.assertRaisesRegex(PermissionError, '^authentication not accepted$'):
			ManagerAccess(broken).unlock()

	def test_reconnection_and_lock(self):
		self.gate.connection_changed(True)
		self.gate.unlock()
		self.gate.admit(Action.READ_DEVICE)
		self.gate.reauthenticate(Action.SAVE_KEYMAP, 'board-session:1')
		self.gate.connection_changed(True)
		with self.assertRaises(PermissionError):
			self.gate.admit(Action.READ_DEVICE)
		self.gate.unlock()
		with self.assertRaises(PermissionError):
			self.gate.admit(Action.SAVE_KEYMAP, 'board-session:1')
		self.gate.lock()
		with self.assertRaises(PermissionError):
			self.gate.admit(Action.READ_LOCAL)

	def test_critical_once_and_exact_target(self):
		self.gate.connection_changed(True)
		self.gate.unlock()
		self.gate.reauthenticate(Action.DELETE_PASSKEY, 'record:1')
		with self.assertRaises(PermissionError):
			self.gate.admit(Action.DELETE_PASSKEY, 'record:2')
		with self.assertRaises(PermissionError):
			self.gate.admit(Action.DELETE_PASSKEY, 'record:1')
		self.gate.reauthenticate(Action.DELETE_PASSKEY, 'record:1')
		self.gate.admit(Action.DELETE_PASSKEY, 'record:1')
		with self.assertRaises(PermissionError):
			self.gate.admit(Action.DELETE_PASSKEY, 'record:1')
		self.gate.reauthenticate(Action.SAVE_KEYMAP, 'record:1')
		with self.assertRaises(PermissionError):
			self.gate.admit(Action.DELETE_PASSKEY, 'record:1')

	def test_expiry(self):
		self.gate.unlock()
		self.gate.reauthenticate(Action.EXPORT_BACKUP, 'file:1')
		self.now += 30
		with self.assertRaises(PermissionError):
			self.gate.admit(Action.EXPORT_BACKUP, 'file:1')
		self.now = 399
		self.gate.reauthenticate(Action.EXPORT_BACKUP, 'file:1')
		self.now = 400
		with self.assertRaises(PermissionError):
			self.gate.admit(Action.EXPORT_BACKUP, 'file:1')
		with self.assertRaises(PermissionError):
			self.gate.admit(Action.READ_LOCAL)

	def test_invalid_clock_and_targets(self):
		self.gate.unlock()
		for target in ('', ' ', 'x'*257, 'bad\x00', None):
			with self.assertRaises(ValueError):
				self.gate.reauthenticate(Action.IMPORT_BACKUP, target)
		self.now -= 1
		with self.assertRaises(PermissionError):
			self.gate.admit(Action.READ_LOCAL)
		self.now = 100
		with self.assertRaises(PermissionError):
			self.gate.admit(Action.READ_LOCAL)
		self.now = float('nan')
		with self.assertRaises(PermissionError):
			self.gate.unlock()

	def test_failed_reauth_clears_grant(self):
		self.gate.unlock()
		self.gate.reauthenticate(Action.IMPORT_BACKUP, 'file:1')
		self.result = False
		with self.assertRaises(PermissionError):
			self.gate.reauthenticate(Action.IMPORT_BACKUP, 'file:1')
		with self.assertRaises(PermissionError):
			self.gate.admit(Action.IMPORT_BACKUP, 'file:1')

	def test_late_provider(self):
		def verify(*args):
			self.now += 120
			return True
		gate = ManagerAccess(verify, lambda: self.now)
		with self.assertRaises(PermissionError):
			gate.unlock()
		with self.assertRaises(PermissionError):
			gate.admit(Action.READ_LOCAL)

	def test_lock_during_provider(self):
		started, release = threading.Event(), threading.Event()
		def verify(*args):
			started.set()
			return release.wait(2)
		gate = ManagerAccess(verify)
		results = []
		def unlock():
			try:
				gate.unlock()
				results.append(True)
			except PermissionError:
				results.append(False)
		worker = threading.Thread(target=unlock)
		worker.start()
		try:
			self.assertTrue(started.wait(2))
			gate.lock()
		finally:
			release.set()
			worker.join(3)
		self.assertEqual(results, [False])
		with self.assertRaises(PermissionError):
			gate.admit(Action.READ_LOCAL)


if __name__ == '__main__':
	unittest.main()

"""Synthetic KDBX only; no pre-existing password database is opened."""
from pathlib import Path
import secrets
import sys
import tempfile
import unittest
from unittest.mock import patch

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / 'tools'))
from manager_access import Action, ManagerAccess
from password_vault_candidate import LocalVaultCandidate
from pykeepass.exceptions import CredentialsError


class VaultTest(unittest.TestCase):
	def setUp(self):
		self.now = 10
		self.access = ManagerAccess(lambda *_: True, lambda: self.now)
		self.access.connection_changed(True)
		self.access.unlock()

	def test_operation_lifetime(self):
		for event in (self.access.lock, lambda: self.access.connection_changed(False),
		              lambda: self.access.connection_changed(True), lambda: setattr(self, 'now', self.now + 30),
		              lambda: self.access.reauthenticate(Action.USE_PC_ITEM, 'another')):
			self.access.connection_changed(True)
			self.access.unlock()
			self.access.reauthenticate(Action.USE_PC_ITEM, 'item')
			data = bytearray(b'test only')
			def transform():
				event()
				return data
			with self.assertRaises(PermissionError):
				self.access.run_vault(Action.USE_PC_ITEM, 'item', transform, lambda _: self.fail('stale output'))
			self.assertFalse(any(data))
		self.access.reauthenticate(Action.USE_PC_ITEM, 'item')
		data = bytearray(b'borrow')
		with self.assertRaises(RuntimeError):
			self.access.run_vault(Action.USE_PC_ITEM, 'item', lambda: data, lambda _: self.fail_delivery())
		self.assertFalse(any(data))

	@staticmethod
	def fail_delivery():
		raise RuntimeError('synthetic failure')

	def test_roundtrip(self):
		with self.assertRaises(ValueError):
			LocalVaultCandidate(self.access, (7, 7))
		v = LocalVaultCandidate(self.access, (7, 9))
		master = secrets.token_urlsafe(24).encode()
		other = LocalVaultCandidate(self.access, (7, 9))
		self.access.reauthenticate(Action.CREATE_PC_VAULT, other.create_target())
		with self.assertRaises(PermissionError):
			v.create(bytearray(master))
		raw = bytearray(master)
		with self.assertRaises(PermissionError):
			v.create(raw)
		self.assertFalse(any(raw))
		self.access.reauthenticate(Action.CREATE_PC_VAULT, v.create_target())
		raw = bytearray(master)
		items = [secrets.token_urlsafe(20) for _ in range(2)]
		with patch('password_vault_candidate.generate_password', side_effect=items):
			cipher = v.create(raw)
		self.assertFalse(any(raw))
		self.assertEqual(cipher[:8], bytes.fromhex('03d9a29a67fb4bb5'))
		for b in [master, items[0].encode(), items[1].encode(), b'KeyCore-0000000000000007']:
			self.assertNotIn(b, cipher)
		with tempfile.TemporaryDirectory() as tmp:
			file = Path(tmp) / 'synthetic.kdbx'
			file.write_bytes(cipher)
			image = file.read_bytes()
		deliveries = []
		def consume(b):
			self.assertEqual(b, items[1].encode())
			deliveries.append(b)
		self.access.reauthenticate(Action.USE_PC_ITEM, v.item_target(7))
		with self.assertRaises(PermissionError):
			v.use(image, 9, bytearray(master), consume)
		for bad, key, error in [(image[:-1], master, ValueError), (image, secrets.token_bytes(20).hex().encode(), CredentialsError)]:
			self.access.reauthenticate(Action.USE_PC_ITEM, v.item_target(9))
			raw = bytearray(key)
			with self.assertRaises(error):
				v.use(bad, 9, raw, consume)
			self.assertFalse(any(raw))
		self.assertFalse(deliveries)
		self.access.reauthenticate(Action.USE_PC_ITEM, v.item_target(9))
		raw = bytearray(master)
		self.assertIsNone(v.use(image, 9, raw, consume))
		self.assertFalse(any(raw))
		self.assertEqual(deliveries, [bytearray(len(items[1]))])
		with self.assertRaises(PermissionError):
			v.use(image, 9, bytearray(master), consume)


if __name__ == '__main__':
	unittest.main()

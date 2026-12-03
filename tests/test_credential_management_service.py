from contextlib import contextmanager
import unittest
from test_credential_catalog import Mock, R
from credential_management_service import CredentialManagementService, DeleteOutcomeUnknown
from credential_selection import SelectionError
from manager_access import Action, ManagerAccess


class Device(Mock):
	def __init__(self):
		super().__init__()
		self.deleted = []
		self.fail = False
		self.ignore = False

	def delete_cred(self, descriptor):
		self.deleted.append(descriptor)
		if self.ignore:
			return
		for key, items in list(self.creds.items()):
			self.creds[key] = [item for item in items if item[R.CREDENTIAL_ID] != descriptor]
			if not self.creds[key]:
				del self.creds[key]
				self.rps = [rp for rp in self.rps if rp[R.RP_ID_HASH] != key]
		self.metadata[R.EXISTING_CRED_COUNT] -= 1
		self.metadata[R.MAX_REMAINING_COUNT] += 1
		if self.fail:
			raise OSError('response lost')


class ManagementTest(unittest.TestCase):
	def setUp(self):
		self.now = 1
		self.access = ManagerAccess(lambda *_: True, lambda: self.now)
		self.access.connection_changed(True)
		self.access.unlock()
		self.device = Device()
		self.held = False
		self.physical = None
		self.service = CredentialManagementService(self.access, self.exclusive, self.open_cm, self.consume_physical)

	@contextmanager
	def exclusive(self):
		self.assertFalse(self.held)
		self.held = True
		try:
			yield
		finally:
			self.held = False

	def open_cm(self):
		self.assertTrue(self.held)
		return self.device

	def consume_physical(self, intent):
		self.assertTrue(self.held)
		approved = self.physical is intent
		self.physical = None
		return approved

	def prepare(self, reauth=True, physical=True):
		rows = self.service.refresh()
		self.assertEqual((rows['existing'], rows['remaining']), (3, 5))
		intent = self.service.prepare_delete(rows['rows'][1]['handle'], True)
		if reauth:
			self.access.reauthenticate(Action.DELETE_PASSKEY, intent.target)
		if physical:
			self.physical = intent
		return intent

	def test_delete_and_refresh(self):
		intent = self.prepare()
		result = self.service.delete(intent)
		self.assertEqual(self.device.deleted, [dict(type='public-key', id=b'two')])
		self.assertEqual((result['existing'], result['remaining']), (2, 6))
		self.assertNotIn('credential_id', result['rows'][0])
		with self.assertRaises(PermissionError):
			self.service.delete(intent)
		self.assertEqual(len(self.device.deleted), 1)
		self.assertEqual(self.service.refresh()['existing'], 2)

	def test_missing_reauthentication(self):
		with self.assertRaises(PermissionError):
			self.service.delete(self.prepare(reauth=False))
		self.assertEqual(self.device.deleted, [])

	def test_missing_physical(self):
		with self.assertRaises(PermissionError):
			self.service.delete(self.prepare(physical=False))
		self.assertEqual(self.device.deleted, [])

	def test_wrong_reauthentication_target(self):
		intent = self.prepare(reauth=False)
		self.access.reauthenticate(Action.DELETE_PASSKEY, 'other')
		with self.assertRaises(PermissionError):
			self.service.delete(intent)
		self.assertEqual(self.device.deleted, [])

	def test_changed_credential(self):
		intent = self.prepare()
		self.device.creds[self.device.rps[0][R.RP_ID_HASH]][1][R.USER]['name'] = 'changed'
		with self.assertRaises(SelectionError):
			self.service.delete(intent)
		self.assertEqual(self.device.deleted, [])

	def test_reconnect_and_relogin(self):
		intent = self.prepare()
		self.access.connection_changed(True)
		self.access.unlock()
		with self.assertRaises(PermissionError):
			self.service.delete(intent)
		self.assertEqual(self.device.deleted, [])

	def test_grant_expired(self):
		intent = self.prepare()
		self.now += 31
		with self.assertRaises(PermissionError):
			self.service.delete(intent)
		self.assertEqual(self.device.deleted, [])

	def test_response_loss_no_retry(self):
		intent = self.prepare()
		self.device.fail = True
		with self.assertRaises(DeleteOutcomeUnknown):
			self.service.delete(intent)
		with self.assertRaises(PermissionError):
			self.service.delete(intent)
		self.assertEqual(len(self.device.deleted), 1)
		self.assertEqual(self.service.refresh()['existing'], 2)

	def test_success_without_removal_is_unknown(self):
		intent = self.prepare()
		self.device.ignore = True
		with self.assertRaises(DeleteOutcomeUnknown):
			self.service.delete(intent)
		self.assertEqual(self.service.refresh()['existing'], 3)

	def test_grant_expires_during_physical_check(self):
		intent = self.prepare()
		def late(_):
			self.now += 31
			return True
		self.service._consume_physical = late
		with self.assertRaises(PermissionError):
			self.service.delete(intent)
		self.assertEqual(self.device.deleted, [])

	def test_cm_permission_failure(self):
		intent = self.prepare()
		def denied():
			raise PermissionError('cm denied')
		self.service._open_cm = denied
		with self.assertRaises(PermissionError):
			self.service.delete(intent)
		self.assertEqual(self.device.deleted, [])

	def test_lock_during_physical_check(self):
		intent = self.prepare()
		def locked(_):
			self.access.lock()
			return True
		self.service._consume_physical = locked
		with self.assertRaises(PermissionError):
			self.service.delete(intent)
		self.assertEqual(self.device.deleted, [])

	def test_locked_read(self):
		self.access.lock()
		with self.assertRaises(PermissionError):
			self.service.refresh()


if __name__ == '__main__':
	unittest.main()

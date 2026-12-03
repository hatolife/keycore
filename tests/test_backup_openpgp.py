from pathlib import Path
import subprocess
import tempfile
import unittest
from test_keymap_history import History, image, DATE
from selective_backup import export
from backup_openpgp import OpenPGP, BackupCryptoError, MAX_CIPHERTEXT
from backup_file import write_backup, read_backup


class CryptoTest(unittest.TestCase):
	@classmethod
	def setUpClass(cls):
		cls.temp = tempfile.TemporaryDirectory()
		cls.addClassCleanup(cls.temp.cleanup)
		cls.home = Path(cls.temp.name)/'keys'
		cls.other = Path(cls.temp.name)/'other'
		for home in (cls.home,cls.other):
			home.mkdir(mode=0o700)
			cls.addClassCleanup(subprocess.run,['gpgconf','--homedir',str(home),'--kill','gpg-agent'],capture_output=True)
		def run(*args):
			return subprocess.run(['gpg','--no-options','--homedir',str(cls.home),'--batch','--pinentry-mode','loopback','--passphrase','',*args],capture_output=True,check=True,timeout=30).stdout
		run('--quick-generate-key','KeyCore test <test@example.invalid>','ed25519','cert','0')
		cls.fpr = next(l.split(':')[9] for l in run('--with-colons','--list-keys').decode().splitlines() if l.startswith('fpr:'))
		run('--quick-add-key',cls.fpr,'cv25519','encr','0')
		cls.crypto = OpenPGP(cls.home)
		cls.data = export(['keyboard'],History(image(4),saved_at=DATE))
		cls.cipher = cls.crypto.encrypt(cls.data,[cls.fpr])

	def test_roundtrip(self):
		self.assertNotIn(self.data,self.cipher)
		self.assertEqual(self.crypto.decrypt(self.cipher),self.data)
		self.assertNotEqual(self.crypto.encrypt(self.data,[self.fpr]),self.cipher)

	def test_wrong_key_and_plaintext(self):
		with self.assertRaises(BackupCryptoError):
			OpenPGP(self.other).decrypt(self.cipher)
		with self.assertRaises(BackupCryptoError):
			self.crypto.decrypt(self.data)

	def test_tampered(self):
		for bad in (self.cipher[:-1], self.cipher[:-30]+bytes([self.cipher[-30]^1])+self.cipher[-29:]):
			with self.assertRaises(BackupCryptoError):
				self.crypto.decrypt(bad)

	def test_recipients_and_limits(self):
		for recipients in ([],['test@example.invalid'],[self.fpr,self.fpr]):
			with self.assertRaises(ValueError):
				self.crypto.encrypt(self.data,recipients)
		with self.assertRaises(ValueError):
			self.crypto.decrypt(b'x'*(MAX_CIPHERTEXT+1))
		with self.assertRaises(ValueError):
			self.crypto.encrypt(b'{}',[self.fpr])

	def test_file(self):
		with tempfile.TemporaryDirectory() as directory:
			path = Path(directory)/'backup.pgp'
			write_backup(path,self.crypto,self.data,[self.fpr])
			before = path.read_bytes()
			self.assertNotIn(self.data,before)
			self.assertEqual(read_backup(path,self.crypto),self.data)
			with self.assertRaises(FileExistsError):
				write_backup(path,self.crypto,self.data,[self.fpr])
			self.assertEqual(path.read_bytes(),before)
			self.assertEqual(list(Path(directory).iterdir()),[path])
			path.write_bytes(self.data)
			with self.assertRaises(BackupCryptoError):
				read_backup(path,self.crypto)

	def test_inventory_metadata_file(self):
		from test_credential_inventory import record
		from credential_inventory import encode, decode
		from passkey_metadata import records, plan_comment, plan_label
		from selective_backup import plan_import
		original = dict(version=1, items=[record()])
		raw = encode(original)
		updated = plan_label(raw, records(raw)[0], '仕事用')
		updated = plan_comment(updated, records(updated)[0], '試験メモ')
		data = export(['inventory'], inventory=decode(updated))
		with tempfile.TemporaryDirectory() as directory:
			path = Path(directory)/'backup.pgp'
			write_backup(path,self.crypto,data,[self.fpr])
			self.assertNotIn('仕事用'.encode(),path.read_bytes())
			self.assertEqual(read_backup(path,self.crypto),data)
			history = History(image(4),saved_at=DATE)
			plan = plan_import(read_backup(path,self.crypto),['inventory'],history,original)
			self.assertEqual(plan['before'],(history.encode(),raw))
			self.assertEqual(plan['after'],(history.encode(),updated))

	def test_independent_recovery_key(self):
		with tempfile.TemporaryDirectory() as directory:
			home = Path(directory)
			def run(*args, data=None, keyring=home):
				return subprocess.run(['gpg','--no-options','--homedir',str(keyring),'--batch','--pinentry-mode','loopback','--passphrase','',*args],input=data,capture_output=True,check=True,timeout=30).stdout
			try:
				run('--quick-generate-key','Recovery test <recovery@example.invalid>','ed25519','cert','0')
				fpr = next(l.split(':')[9] for l in run('--with-colons','--list-keys').decode().splitlines() if l.startswith('fpr:'))
				run('--quick-add-key',fpr,'cv25519','encr','0')
				public = run('--export',fpr)
				run('--import',data=public,keyring=self.home)
				cipher = self.crypto.encrypt(self.data,[self.fpr,fpr])
				self.assertEqual(self.crypto.decrypt(cipher),self.data)
				self.assertEqual(OpenPGP(home).decrypt(cipher),self.data)
				with self.assertRaises(BackupCryptoError):
					OpenPGP(home).decrypt(self.cipher)
			finally:
				subprocess.run(['gpgconf','--homedir',str(home),'--kill','gpg-agent'],capture_output=True)


if __name__ == '__main__':
	unittest.main()

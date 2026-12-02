from pathlib import Path
import subprocess
import tempfile
import unittest
from test_keymap_history import History, image, DATE
from selective_backup import export
from backup_openpgp import OpenPGP, BackupCryptoError, MAX_CIPHERTEXT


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


if __name__ == '__main__':
	unittest.main()

import os
from pathlib import Path
import subprocess
import sys
import tempfile
import unittest

sys.path.insert(0, str(Path(__file__).resolve().parents[1]/"tools"))
from backup_passphrase import PassphraseBackup, BackupCryptoError, MAX_CIPHERTEXT
from selective_backup import export
from backup_file import read_backup, write_backup


@unittest.skipUnless(os.name == 'posix', 'requires anonymous inherited pipe')
class PassphraseTest(unittest.TestCase):
	def setUp(self):
		self.temp = tempfile.TemporaryDirectory()
		self.addCleanup(self.temp.cleanup)
		self.home = Path(self.temp.name)/'keys'
		self.home.mkdir(mode=0o700)
		self.addCleanup(subprocess.run, ['gpgconf', '--homedir', str(self.home), '--kill', 'gpg-agent'], capture_output=True)
		self.crypto = PassphraseBackup(self.home)
		self.data = export(['inventory'], inventory=dict(version=1, items=[]))
		self.password = '試験専用の長いパスフレーズ'.encode()
		self.cipher = self.crypto.encrypt(self.data, self.password)

	def test_roundtrip_and_file(self):
		self.assertNotIn(self.data, self.cipher)
		self.assertEqual(self.crypto.decrypt(self.cipher, self.password), self.data)
		self.assertNotEqual(self.crypto.encrypt(self.data, self.password), self.cipher)
		path = Path(self.temp.name)/'backup.pgp'
		write_backup(path, self.crypto, self.data, self.password)
		# 復号手段を束縛し、既存のファイル入力経路を利用する。
		class Reader:
			def decrypt(_, cipher):
				return self.crypto.decrypt(cipher, self.password)
		self.assertEqual(read_backup(path, Reader()), self.data)

	def test_reject(self):
		with self.assertRaises(BackupCryptoError):
			self.crypto.decrypt(self.cipher, b'wrong')
		for bad in (self.data, self.cipher[:-1], self.cipher[:-20]+bytes([self.cipher[-20]^1])+self.cipher[-19:]):
			with self.assertRaises(BackupCryptoError):
				self.crypto.decrypt(bad, self.password)
		for password in (b'', b'x\nx', b'x\r', b'x\0', b'x'*257, 'text'):
			with self.assertRaises(ValueError):
				self.crypto.encrypt(self.data, password)
		with self.assertRaises(ValueError):
			self.crypto.decrypt(b'x'*(MAX_CIPHERTEXT+1), self.password)
		with self.assertRaises(ValueError):
			self.crypto.encrypt(b'{}', self.password)

	def test_independent_gpg(self):
		# 秘密鍵を持たない別の鍵リングでも標準GnuPGで復号できる。
		other = Path(self.temp.name)/'other'
		other.mkdir(mode=0o700)
		self.addCleanup(subprocess.run, ['gpgconf', '--homedir', str(other), '--kill', 'gpg-agent'], capture_output=True)
		path = Path(self.temp.name)/'encrypted.pgp'
		path.write_bytes(self.cipher)
		command = ['gpg', '--no-options', '--homedir', str(other), '--batch', '--no-tty', '--pinentry-mode', 'loopback', '--no-symkey-cache', '--passphrase-fd', '0', '--output', '-', '--decrypt', str(path)]
		result = subprocess.run(command, input=self.password+b'\n', capture_output=True, timeout=30, check=True)
		self.assertEqual(result.stdout, self.data)


if __name__ == '__main__':
	unittest.main()

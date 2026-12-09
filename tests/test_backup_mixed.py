import os
from pathlib import Path
import subprocess
import sys
import tempfile
import unittest
from unittest.mock import patch

sys.path.insert(0, str(Path(__file__).resolve().parents[1]/"tools"))
from backup_mixed import MixedBackup, BackupCryptoError
from backup_openpgp import OpenPGP
from backup_passphrase import PassphraseBackup
from backup_packets import public_key_envelope, symmetric_key_envelope, validate_envelope
from selective_backup import export


@unittest.skipUnless(os.name == 'posix', 'requires anonymous inherited pipe')
class MixedTest(unittest.TestCase):
	def setUp(self):
		self.temp = tempfile.TemporaryDirectory()
		self.addCleanup(self.temp.cleanup)
		self.key = self.home('key')
		self.public = self.home('public')
		self.empty = self.home('empty')
		self.run_gpg(self.key, ['--pinentry-mode', 'loopback', '--passphrase', '', '--quick-generate-key', 'KeyCore test <test@example.invalid>', 'rsa2048', 'encr', '1d'])
		self.fpr = next(line.split(':')[9] for line in self.run_gpg(self.key, ['--with-colons', '--list-keys']).decode().splitlines() if line.startswith('fpr:'))
		self.run_gpg(self.public, ['--import'], self.run_gpg(self.key, ['--export', self.fpr]))
		self.data = export(['inventory'], inventory=dict(version=1, items=[]))
		self.password = '試験専用の長いパスフレーズ'.encode()
		self.crypto = MixedBackup(self.public)
		self.cipher = self.crypto.encrypt(self.data, [self.fpr], self.password)

	def home(self, name):
		path = Path(self.temp.name)/name
		path.mkdir(mode=0o700)
		self.addCleanup(subprocess.run, ['gpgconf', '--homedir', str(path), '--kill', 'all'], capture_output=True)
		return path

	def run_gpg(self, home, options, data=None):
		return subprocess.run(['gpg', '--no-options', '--homedir', str(home), '--batch', '--no-tty'] + options, input=data, capture_output=True, timeout=30, check=True).stdout

	def test_independent_methods(self):
		# 公開鍵のみの環境で作った同じ暗号文を、独立した環境でそれぞれ復号する。
		self.assertEqual(MixedBackup(self.empty).decrypt(self.cipher, self.password), self.data)
		self.assertEqual(MixedBackup(self.key).decrypt_with_key(self.cipher), self.data)
		# GnuPG単体の混合形式互換は正しい試験用パスフレーズで確認する。
		self.assertEqual(self.run_gpg(self.empty, ['--pinentry-mode', 'loopback', '--no-symkey-cache', '--passphrase', self.password.decode(), '--decrypt'], self.cipher), self.data)
		self.assertEqual(self.run_gpg(self.key, ['--pinentry-mode', 'error', '--decrypt'], public_key_envelope(self.cipher)), self.data)
		self.assertNotEqual(self.crypto.encrypt(self.data, [self.fpr], self.password), self.cipher)
		with self.assertRaises(BackupCryptoError):
			MixedBackup(self.empty).decrypt_with_key(self.cipher)
		# 秘密鍵がある環境でも誤パスフレーズを成功とみなさない。
		with self.assertRaises(BackupCryptoError):
			MixedBackup(self.key).decrypt(self.cipher, b'wrong')

	def test_password_with_secret_key(self):
		# 秘密鍵が存在する環境でも、選択した方式だけをGnuPGに渡す。
		crypto = MixedBackup(self.key)
		original = crypto._symmetric
		def check(options, data, passphrase):
			validate_envelope(data, False, True)
			self.assertEqual(data, symmetric_key_envelope(self.cipher))
			return original(options, data, passphrase)
		with patch.object(crypto, "_symmetric", side_effect=check) as decrypt:
			self.assertEqual(crypto.decrypt(self.cipher, self.password), self.data)
			with self.assertRaises(BackupCryptoError):
				crypto.decrypt(self.cipher, b"wrong")
			self.assertEqual(decrypt.call_count, 2)

	def test_key_without_passphrase(self):
		# 仮パスフレーズを使用する対称鍵試行に依存しないことを確認する。
		with patch.object(MixedBackup, "_symmetric", side_effect=AssertionError("unexpected symmetric attempt")):
			self.assertEqual(MixedBackup(self.key).decrypt_with_key(self.cipher), self.data)
			with self.assertRaises(BackupCryptoError):
				MixedBackup(self.empty).decrypt_with_key(self.cipher)

	def test_reject(self):
		with self.assertRaises(BackupCryptoError):
			MixedBackup(self.empty).decrypt(self.cipher, b'wrong')
		for bad in (self.data, self.cipher[:-1], self.cipher[:-20]+bytes([self.cipher[-20]^1])+self.cipher[-19:]):
			with self.assertRaises(BackupCryptoError):
				MixedBackup(self.empty).decrypt(bad, self.password)
			with self.assertRaises(BackupCryptoError):
				MixedBackup(self.key).decrypt_with_key(bad)
		for recipients in ([], [self.fpr, self.fpr], ['invalid'], [self.fpr.lower()]):
			with self.assertRaises(ValueError):
				self.crypto.encrypt(self.data, recipients, self.password)
		with self.assertRaises(BackupCryptoError):
			self.crypto.encrypt(self.data, ['A'*40], self.password)
		with self.assertRaises(ValueError):
			self.crypto.encrypt(self.data, [self.fpr], b'')
		with self.assertRaises(ValueError):
			self.crypto.encrypt(b'{}', [self.fpr], self.password)

	def test_protected_key(self):
		key = self.home('protected')
		public = self.home('protected-public')
		password = b'test-only-key-passphrase'
		self.run_gpg(key, ['--pinentry-mode', 'loopback', '--passphrase', password.decode(), '--quick-generate-key', 'KeyCore protected test <protected@example.invalid>', 'rsa2048', 'encr', '1d'])
		fpr = next(line.split(':')[9] for line in self.run_gpg(key, ['--with-colons', '--list-keys']).decode().splitlines() if line.startswith('fpr:'))
		self.run_gpg(public, ['--import'], self.run_gpg(key, ['--export', fpr]))
		cipher = MixedBackup(public).encrypt(self.data, [fpr], self.password)
		subprocess.run(['gpgconf', '--homedir', str(key), '--kill', 'all'], capture_output=True, check=True)
		with self.assertRaises(BackupCryptoError):
			MixedBackup(key).decrypt_with_key(cipher, b'wrong')
		self.assertEqual(MixedBackup(key).decrypt_with_key(cipher, password), self.data)
		# 正しい鍵パスフレーズの直後もキャッシュを認証結果として受理しない。
		for wrong in (b'wrong', self.password):
			with self.assertRaises(BackupCryptoError):
				MixedBackup(key).decrypt_with_key(cipher, wrong)
		self.assertEqual(MixedBackup(key).decrypt_with_key(cipher, password), self.data)
		self.assertEqual(MixedBackup(self.empty).decrypt(cipher, self.password), self.data)
		# バックアップ用パスフレーズでの復号を秘密鍵方式の成功とみなさない。
		with self.assertRaises(BackupCryptoError):
			MixedBackup(key).decrypt_with_key(cipher, self.password)

	def test_explicit_passphrase_requires_protected_local_key(self):
		# 無保護の秘密鍵と空鍵リングでは明示パスフレーズによる成功を返さない。
		for home in (self.key, self.empty):
			with self.assertRaises(BackupCryptoError):
				MixedBackup(home).decrypt_with_key(self.cipher, b'test-only-key-passphrase')
		self.assertEqual(MixedBackup(self.key).decrypt_with_key(self.cipher), self.data)

	def test_protected_subkey_and_multiple_recipients(self):
		# 暗号化専用サブキーを持つ保護鍵と別の無保護受信者が同居しても方式を分離する。
		password = b'test-only-subkey-passphrase'
		self.run_gpg(self.key, ['--pinentry-mode', 'loopback', '--passphrase', password.decode(), '--quick-generate-key', 'KeyCore subkey test <subkey@example.invalid>', 'rsa2048', 'cert', '1d'])
		fpr = next(line.split(':')[9] for line in self.run_gpg(self.key, ['--with-colons', '--list-keys', 'subkey@example.invalid']).decode().splitlines() if line.startswith('fpr:'))
		self.run_gpg(self.key, ['--pinentry-mode', 'loopback', '--passphrase', password.decode(), '--quick-add-key', fpr, 'rsa2048', 'encr', '1d'])
		self.run_gpg(self.public, ['--import'], self.run_gpg(self.key, ['--export', fpr]))
		crypto = MixedBackup(self.key)
		cipher = self.crypto.encrypt(self.data, [self.fpr, fpr], self.password)
		self.assertEqual(crypto.decrypt_with_key(cipher, password), self.data)
		with self.assertRaises(BackupCryptoError):
			crypto.decrypt_with_key(cipher, b'wrong')
		self.assertEqual(crypto.decrypt_with_key(cipher, password), self.data)
		self.assertEqual(crypto.decrypt(cipher, self.password), self.data)

	def test_external_key_not_queried_for_passphrase(self):
		# agentが外部トークンまたは無保護鍵を報告した場合に検証コマンドを発行しない。
		crypto = MixedBackup(self.key)
		grip = 'A'*40
		for kind, protection in [(b'T', b'P'), (b'D', b'-')]:
			with patch.object(crypto, '_agent', return_value=[b'S KEYINFO '+grip.encode()+b' '+kind+b' - - 1 '+protection+b' - - -', b'OK']) as agent:
				self.assertFalse(crypto._verify_key_passphrase(grip, b'test-only'))
				agent.assert_called_once_with(['KEYINFO '+grip])

	def test_single_method_rejected(self):
		public = OpenPGP(self.public).encrypt(self.data, [self.fpr])
		password = PassphraseBackup(self.empty).encrypt(self.data, self.password)
		with self.assertRaises(BackupCryptoError):
			MixedBackup(self.key).decrypt_with_key(public)
		with self.assertRaises(BackupCryptoError):
			MixedBackup(self.empty).decrypt(password, self.password)
		with self.assertRaises(BackupCryptoError):
			PassphraseBackup(self.empty).decrypt(self.cipher, self.password)


if __name__ == '__main__':
	unittest.main()

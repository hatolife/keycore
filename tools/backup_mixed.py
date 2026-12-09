"""公開鍵またはパスフレーズのいずれかで復号する標準OpenPGPのホスト用試作。"""
import re
from backup_passphrase import PassphraseBackup
from backup_openpgp import BackupCryptoError, MAX_CIPHERTEXT, OpenPGP
from backup_packets import public_key_envelope
from selective_backup import decode, MAX_BYTES


class MixedBackup(PassphraseBackup):
	def encrypt(self, data, recipients, passphrase):
		decode(data)
		# 本人確認済みの完全なフィンガープリントのみ受理する。
		if not isinstance(recipients, (tuple, list)) or not 1 <= len(recipients) <= 8 or any(not isinstance(r,str) or not re.fullmatch(r'[0-9A-F]{40}',r) for r in recipients) or len(set(recipients)) != len(recipients):
			raise ValueError('invalid verified recipient fingerprints')
		# セッション鍵自体もAES256でパスフレーズ保護する。既定の3DESに依存しない。
		options = ['--rfc4880', '--compress-algo', 'none', '--cipher-algo', 'AES256', '--s2k-cipher-algo', 'AES256', '--s2k-mode', '3', '--s2k-digest-algo', 'SHA256', '--s2k-count', '65011712', '--trust-model', 'always']
		for recipient in recipients:
			options += ['--recipient', recipient]
		result, status = self._symmetric(options + ['--symmetric', '--encrypt'], data, passphrase)
		if b'END_ENCRYPTION' not in status or not 0 < len(result) <= MAX_CIPHERTEXT:
			raise BackupCryptoError('invalid encrypted backup')
		self._check_envelope(result, True, True)
		return result

	def _verified(self, result, status, symmetric):
		# 復号成功だけでなく、指定された方式で復号したことを確認する。
		if not {b'ENC_TO', b'NEED_PASSPHRASE_SYM', b'DECRYPTION_OKAY', b'GOODMDC'} <= status or status & {b'BADMDC', b'DECRYPTION_FAILED'} or (b'DECRYPTION_KEY' in status) == symmetric:
			raise BackupCryptoError('backup integrity or requested recovery method not verified')
		decode(result)
		return result

	def decrypt(self, data, passphrase):
		if not isinstance(data, bytes) or not 0 < len(data) <= MAX_CIPHERTEXT:
			raise ValueError('invalid encrypted backup size')
		self._check_envelope(data, True, True)
		# 秘密鍵による代替復号をパスフレーズ検証の成功とはみなさない。
		result, status = self._symmetric(['--max-output', str(MAX_BYTES), '--decrypt'], data, passphrase)
		return self._verified(result, status, True)

	def decrypt_with_key(self, data, key_passphrase=None):
		if not isinstance(data, bytes) or not 0 < len(data) <= MAX_CIPHERTEXT:
			raise ValueError('invalid encrypted backup size')
		self._check_envelope(data, True, True)
		# 鍵パスフレーズ未指定時は対称鍵試行を行わず、秘密鍵方式だけを検証する。
		if key_passphrase is None:
			return OpenPGP.decrypt(self, public_key_envelope(data))
		# 明示した鍵パスフレーズの従来の復号方式確認は維持する。
		result, status = self._symmetric(['--max-output', str(MAX_BYTES), '--decrypt'], data, key_passphrase)
		return self._verified(result, status, False)

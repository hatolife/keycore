"""OpenPGPバックアップ試作。鍵管理と利用者認証は上位層の責務。"""
from pathlib import Path
import re
import subprocess
from selective_backup import decode, MAX_BYTES

from backup_packets import MAX_CIPHERTEXT, validate_envelope


class BackupCryptoError(RuntimeError):
	pass


class OpenPGP:
	def __init__(self, home, executable='gpg'):
		# 既存の明示的な鍵リングのみを利用し、既定の個人鍵リングを選択しない。
		self.home = Path(home).resolve(strict=True)
		if not self.home.is_dir():
			raise ValueError('invalid GnuPG home')
		self.executable = executable

	def _run(self, options, data):
		command = [self.executable, '--no-options', '--homedir', str(self.home), '--batch', '--no-tty', '--pinentry-mode', 'error', '--disable-dirmngr', '--no-auto-key-retrieve', '--no-auto-key-locate', '--status-fd', '2', '--output', '-']
		try:
			result = subprocess.run(command + options, input=data, capture_output=True, timeout=30, check=False)
		except (OSError, subprocess.TimeoutExpired) as error:
			raise BackupCryptoError('OpenPGP operation failed') from None
		# 鍵名や復号時の診断をログに出さない。
		status = {line.split(b' ',2)[1] for line in result.stderr.splitlines() if line.startswith(b'[GNUPG:] ') and len(line.split(b' ',2)) >= 2}
		if result.returncode:
			raise BackupCryptoError('OpenPGP operation failed')
		return result.stdout, status

	@staticmethod
	def _check_envelope(data, public, symmetric):
		try:
			validate_envelope(data, public, symmetric)
		except ValueError:
			raise BackupCryptoError('invalid OpenPGP backup envelope') from None

	def encrypt(self, data, recipients):
		decode(data)
		# 受信者は本人確認済みの完全なv4フィンガープリントを明示する。
		if not isinstance(recipients, (tuple, list)) or not 1 <= len(recipients) <= 8 or any(not isinstance(r,str) or not re.fullmatch(r'[0-9A-F]{40}',r) for r in recipients) or len(set(recipients)) != len(recipients):
			raise ValueError('invalid verified recipient fingerprints')
		options = ['--rfc4880', '--compress-algo', 'none', '--cipher-algo', 'AES256', '--trust-model', 'always']
		for r in recipients:
			options += ['--recipient', r]
		result, status = self._run(options + ['--encrypt'], data)
		if b'END_ENCRYPTION' not in status or not 0 < len(result) <= MAX_CIPHERTEXT:
			raise BackupCryptoError('invalid encrypted backup')
		self._check_envelope(result, True, False)
		return result

	def decrypt(self, data):
		if not isinstance(data,bytes) or not 0 < len(data) <= MAX_CIPHERTEXT:
			raise ValueError('invalid encrypted backup size')
		self._check_envelope(data, True, False)
		# MDC確認済みのOpenPGP暗号文だけを受理する。復号済みデータを先に反映しない。
		result, status = self._run(['--max-output',str(MAX_BYTES),'--decrypt'],data)
		if not {b'DECRYPTION_KEY',b'DECRYPTION_OKAY',b'GOODMDC'} <= status or status & {b'BADMDC',b'DECRYPTION_FAILED'}:
			raise BackupCryptoError('backup integrity not verified')
		decode(result)
		return result

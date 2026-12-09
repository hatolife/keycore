"""GnuPGによるパスフレーズ方式のホスト用試作。"""
import os
import subprocess
from backup_openpgp import BackupCryptoError, MAX_CIPHERTEXT, OpenPGP
from selective_backup import decode, MAX_BYTES


class PassphraseBackup(OpenPGP):
	def _symmetric(self, options, data, passphrase):
		result, records = self._symmetric_details(options, data, passphrase)
		return result, {record[0] for record in records}

	def _symmetric_details(self, options, data, passphrase):
		# パスフレーズは引数・環境変数・ファイルに置かず専用の匿名パイプで渡す。
		if not isinstance(passphrase, bytes) or not 1 <= len(passphrase) <= 256 or any(c in passphrase for c in (b'\n', b'\r', b'\0')):
			raise ValueError('invalid passphrase')
		if os.name != 'posix':
			raise BackupCryptoError('anonymous passphrase pipe unsupported')
		read_fd, write_fd = os.pipe()
		try:
			try:
				os.write(write_fd, passphrase)
				os.write(write_fd, b'\n')
			finally:
				os.close(write_fd)
			command = [self.executable, '--no-options', '--homedir', str(self.home), '--batch', '--no-tty', '--pinentry-mode', 'loopback', '--no-symkey-cache', '--disable-dirmngr', '--no-auto-key-retrieve', '--no-auto-key-locate', '--passphrase-fd', str(read_fd), '--status-fd', '2', '--output', '-']
			result = subprocess.run(command + options, input=data, capture_output=True, timeout=30, check=False, pass_fds=(read_fd,))
		except (OSError, subprocess.TimeoutExpired):
			raise BackupCryptoError('OpenPGP operation failed') from None
		finally:
			os.close(read_fd)
		records = [line[len(b'[GNUPG:] '):].split() for line in result.stderr.splitlines() if line.startswith(b'[GNUPG:] ')]
		if result.returncode:
			raise BackupCryptoError('OpenPGP operation failed')
		return result.stdout, [record for record in records if record]

	def encrypt(self, data, passphrase):
		decode(data)
		options = ['--rfc4880', '--compress-algo', 'none', '--cipher-algo', 'AES256', '--s2k-mode', '3', '--s2k-digest-algo', 'SHA256', '--s2k-count', '65011712', '--symmetric']
		result, status = self._symmetric(options, data, passphrase)
		if b'END_ENCRYPTION' not in status or not 0 < len(result) <= MAX_CIPHERTEXT:
			raise BackupCryptoError('invalid encrypted backup')
		self._check_envelope(result, False, True)
		return result

	def decrypt(self, data, passphrase):
		if not isinstance(data, bytes) or not 0 < len(data) <= MAX_CIPHERTEXT:
			raise ValueError('invalid encrypted backup size')
		self._check_envelope(data, False, True)
		result, status = self._symmetric(['--max-output', str(MAX_BYTES), '--decrypt'], data, passphrase)
		if not {b'NEED_PASSPHRASE_SYM', b'DECRYPTION_OKAY', b'GOODMDC'} <= status or status & {b'ENC_TO', b'BADMDC', b'DECRYPTION_FAILED'}:
			raise BackupCryptoError('backup integrity not verified')
		decode(result)
		return result

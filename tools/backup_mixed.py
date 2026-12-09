"""公開鍵またはパスフレーズのいずれかで復号する標準OpenPGPのホスト用試作。"""
import re
import os
import subprocess
from backup_passphrase import PassphraseBackup
from backup_openpgp import BackupCryptoError, MAX_CIPHERTEXT, OpenPGP
from backup_packets import public_key_envelope, symmetric_key_envelope, public_key_candidates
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

	def _local_key_candidates(self, key_ids):
		# GnuPGの鍵情報から実際の受信者に対応するv4鍵指紋とkeygripを取得する。
		listing, _ = self._run(['--with-colons', '--with-keygrip', '--list-secret-keys'], b'')
		keys = {key_id: [] for key_id in key_ids}
		key_id, fingerprint = None, None
		for record in listing.splitlines():
			fields = record.split(b':')
			if fields[0] in (b'sec', b'ssb'):
				key_id = fields[4].decode('ascii') if len(fields) > 4 and re.fullmatch(rb'[0-9A-F]{16}', fields[4]) else None
				fingerprint = None
			elif fields[0] == b'fpr' and len(fields) > 9 and re.fullmatch(rb'[0-9A-F]{40}', fields[9]):
				fingerprint = fields[9].decode('ascii')
			elif fields[0] == b'grp' and key_id in keys and fingerprint and fingerprint.endswith(key_id) and len(fields) > 9 and re.fullmatch(rb'[0-9A-F]{40}', fields[9]):
				keys[key_id].append((fingerprint, fields[9].decode('ascii')))
				key_id, fingerprint = None, None
		return {key_id: values[0] for key_id, values in keys.items() if len(values) == 1}

	def _agent(self, commands, passphrase=None):
		# agentの通常の設定・キャッシュを消去せず、パスフレーズは匿名パイプだけで渡す。
		command = ['gpg-connect-agent', '--homedir', str(self.home), '--no-history']
		read_fd = None
		try:
			if passphrase is not None:
				read_fd, write_fd = os.pipe()
				try:
					os.write(write_fd, passphrase)
				finally:
					os.close(write_fd)
				command += ['OPTION pinentry-mode=loopback', f'/definqfile PASSPHRASE /dev/fd/{read_fd}']
			result = subprocess.run(command + commands + ['/bye'], stdin=subprocess.DEVNULL, capture_output=True, timeout=30, check=False, pass_fds=() if read_fd is None else (read_fd,))
		except (OSError, subprocess.TimeoutExpired):
			raise BackupCryptoError('OpenPGP agent operation failed') from None
		finally:
			if read_fd is not None:
				os.close(read_fd)
		# gpg-connect-agentはERR応答でも終了コード0になり得る。
		lines = result.stdout.splitlines()
		if result.returncode or not lines or lines[-1] != b'OK' or any(line.startswith(b'ERR') for line in lines):
			return []
		return lines

	def _verify_key_passphrase(self, grip, passphrase):
		# 外部トークン・無保護鍵をパスフレーズ検証へ渡さない。
		keyinfo = [line.split() for line in self._agent(['KEYINFO '+grip]) if line.startswith(b'S KEYINFO ')]
		if len(keyinfo) != 1 or len(keyinfo[0]) < 8 or keyinfo[0][2] != grip.encode() or keyinfo[0][3] != b'D' or keyinfo[0][7] != b'P':
			return False
		# PASSWD --verifyは変更操作ではなく、キャッシュ済みでも入力パスフレーズを検証する。
		lines = self._agent(['PASSWD --verify '+grip], passphrase)
		return lines.count(b'INQUIRE PASSPHRASE') == 1 and lines.count(b'OK') == 2

	def decrypt(self, data, passphrase):
		if not isinstance(data, bytes) or not 0 < len(data) <= MAX_CIPHERTEXT:
			raise ValueError('invalid encrypted backup size')
		self._check_envelope(data, True, True)
		# 公開鍵パケットを除き、鍵リングの状態に依存せずパスフレーズ方式だけを検証する。
		return PassphraseBackup.decrypt(self, symmetric_key_envelope(data), passphrase)

	def decrypt_with_key(self, data, key_passphrase=None):
		if not isinstance(data, bytes) or not 0 < len(data) <= MAX_CIPHERTEXT:
			raise ValueError('invalid encrypted backup size')
		self._check_envelope(data, True, True)
		# 鍵パスフレーズ未指定時は対称鍵試行を行わず、秘密鍵方式だけを検証する。
		if key_passphrase is None:
			return OpenPGP.decrypt(self, public_key_envelope(data))
		# 明示パスフレーズでは保護されたローカルソフトウェア鍵だけを選択・検証する。
		if not isinstance(key_passphrase, bytes) or not 1 <= len(key_passphrase) <= 255 or any(c in key_passphrase for c in (b'\n', b'\r', b'\0')):
			raise ValueError('invalid key passphrase')
		if os.name != 'posix' or not os.path.isdir('/dev/fd'):
			raise BackupCryptoError('anonymous agent passphrase pipe unsupported')
		try:
			candidates = public_key_candidates(data)
		except ValueError:
			raise BackupCryptoError('unsupported explicit recovery recipient') from None
		keys = self._local_key_candidates({key_id for key_id, _ in candidates})
		for key_id, selected in candidates:
			if key_id not in keys:
				continue
			fingerprint, grip = keys[key_id]
			if not self._verify_key_passphrase(grip, key_passphrase):
				continue
			result, records = self._symmetric_details(['--max-output', str(MAX_BYTES), '--decrypt'], selected, key_passphrase)
			status = {record[0] for record in records}
			used = [record[1] for record in records if record[0] == b'DECRYPTION_KEY' and len(record) > 1]
			if used != [fingerprint.encode()] or not {b'DECRYPTION_OKAY', b'GOODMDC'} <= status or status & {b'NEED_PASSPHRASE_SYM', b'BADMDC', b'DECRYPTION_FAILED'}:
				raise BackupCryptoError('backup integrity or requested recovery key not verified')
			decode(result)
			return result
		raise BackupCryptoError('explicit recovery key passphrase not verified')

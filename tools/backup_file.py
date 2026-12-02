"""暗号化バックアップのファイル入出力。インポートの反映は行わない。"""
import os
from pathlib import Path
import stat
import tempfile
from backup_openpgp import MAX_CIPHERTEXT


def write_backup(path, crypto, data, recipients):
	# 平文をディスクに書かず、暗号化成功後だけ一時ファイルを作る。
	cipher = crypto.encrypt(data, recipients)
	if not isinstance(cipher, bytes) or not 0 < len(cipher) <= MAX_CIPHERTEXT:
		raise ValueError('invalid ciphertext size')
	path = Path(path)
	fd, temporary = tempfile.mkstemp(prefix='.keycore-backup-', dir=path.parent)
	try:
		with os.fdopen(fd, 'wb') as output:
			output.write(cipher)
			output.flush()
			os.fsync(output.fileno())
		# 同じファイルシステム内で公開し、既存ファイルへの上書きを拒否する。
		os.link(temporary, path)
	finally:
		os.unlink(temporary)


def read_backup(path, crypto):
	# 通常ファイルのみ受理し、読み込み量を制限する。
	flags = os.O_RDONLY | getattr(os, 'O_BINARY', 0) | getattr(os, 'O_NONBLOCK', 0)
	with os.fdopen(os.open(path, flags), 'rb') as source:
		info = os.fstat(source.fileno())
		if not stat.S_ISREG(info.st_mode) or not 0 < info.st_size <= MAX_CIPHERTEXT:
			raise ValueError('invalid encrypted backup file')
		data = source.read(MAX_CIPHERTEXT+1)
		if not 0 < len(data) <= MAX_CIPHERTEXT:
			raise ValueError('invalid encrypted backup size')
	return crypto.decrypt(data)

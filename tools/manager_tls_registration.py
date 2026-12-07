#!/usr/bin/env python3
"""独立確認済みの公開証明書指紋から登録局署名対象を作成する。"""
import argparse
import hashlib
import hmac
from pathlib import Path
import re
import struct
import sys


def registration_message(certificate, device, revision, fingerprint):
	# 指紋は別経路で確認した値を要求し、入力証明書から自動採用しない。
	if not 1 <= len(certificate) <= 1024 or type(device) is not int or not 1 <= device <= 0xffffffffffffffff or type(revision) is not int or not 1 <= revision <= 0xffffffff:
		raise ValueError('invalid certificate size, device or revision')
	if not isinstance(fingerprint, str) or not re.fullmatch(r'[0-9a-fA-F]{64}', fingerprint):
		raise ValueError('expected independently verified SHA-256 fingerprint')
	expected = bytes.fromhex(fingerprint)
	if not any(expected) or not hmac.compare_digest(hashlib.sha256(certificate).digest(), expected):
		raise ValueError('certificate fingerprint mismatch')
	return struct.pack('<4sB3xQI32s', b'KCTR', 1, device, revision, expected)


def main():
	parser = argparse.ArgumentParser(description=__doc__)
	parser.add_argument('certificate', type=Path, help='公開証明書DER（秘密鍵ではない）')
	parser.add_argument('--device', required=True, type=lambda s: int(s, 0))
	parser.add_argument('--revision', required=True, type=int)
	parser.add_argument('--fingerprint', required=True, help='別経路で確認したSHA-256指紋64桁')
	parser.add_argument('--output', required=True, type=Path)
	args = parser.parse_args()
	try:
		with args.certificate.open('rb') as f:
			certificate = f.read(1025)
		message = registration_message(certificate, args.device, args.revision, args.fingerprint)
		with args.output.open('xb') as f:
			f.write(message)
	except (ValueError, OSError) as e:
		print(str(e), file=sys.stderr)
		return 1
	return 0


if __name__ == '__main__':
	sys.exit(main())

"""0122。1回限りの試験用登録情報。製造ツールや鍵ファイルとして使用しない。"""
import os
import sys

from cryptography.hazmat.primitives.ciphers.aead import AESGCM
from device_keys_vectors import le, mac


def registration():
	board, chip = b"\x02" + bytes(15), b"\x01" + bytes(17)
	version = bytes((3, 7, 9, 0, 2, 1, 4))
	raw, key_id, secret, nonce = (os.urandom(n) for n in (32, 16, 16, 12))
	master = mac(b"KCR5\x01" + board + key_id + le(13), raw)
	confirmation = mac(master, b"KCK5\x01\x01" + bytes(25) + b"\x01")
	binding = board + le(0x4b410001, 5)
	envelope = mac(master, b"KCK5\x01\x06\x00" + binding + b"\x01")
	header = b"KCVD\x01" + binding + le(41)
	data_key = mac(envelope, b"KeyCore/Manager/v1/vault-data" + header + b"\x01")
	image = header + nonce + AESGCM(data_key).encrypt(nonce, secret + chip + version, header)
	return raw + key_id + confirmation + image + secret


if __name__ == "__main__":
	if sys.stdout.isatty():
		raise SystemExit("pipe test inputs to the host test")
	sys.stdout.buffer.write(registration())
	if sys.argv[1:] == ["--pair"]:
		sys.stdout.buffer.write(registration())

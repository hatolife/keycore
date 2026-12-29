"""0093。ホスト試験用の一回限りの入力と期待値をパイプ内だけに生成する。"""
import hmac
import os
import struct
import sys
from cryptography.hazmat.primitives.ciphers.aead import AESGCM


def mac(key, msg):
    return hmac.digest(key, msg, "sha256")


def le(*words):
    return struct.pack("<" + "I" * len(words), *words)


def fixture():
    device, key, vault = (os.urandom(16) for _ in range(3))
    raw, dek, factor = (os.urandom(32) for _ in range(3))
    nonce = os.urandom(12)

    def master(secret):
        return mac(b"KCR5\x01" + device + key + le(13), secret)

    def expand(purpose, identity=bytes(16), obj=0, generation=0, data_type=0, root=raw):
        info = b"KCK5\x01" + bytes([purpose, data_type]) + identity + le(obj, generation)
        return mac(master(root), info + b"\x01")

    def image(purpose):
        header = b"KCVD\x01" + vault + le(190, 7, 32)
        data_key = mac(expand(purpose, vault, 190, 7), b"KeyCore/Manager/v1/vault-data" + header + b"\x01")
        return header + nonce + AESGCM(data_key).encrypt(nonce, dek, header)

    protection = mac(expand(2, vault, 0, 7), factor)
    wrap = AESGCM(protection).encrypt(nonce, dek, b"KCVW\x01\x01" + vault + le(7))
    other = os.urandom(32)
    return b"".join((device, key, expand(1), raw, vault, dek, factor, nonce, wrap, image(3), image(5),
                     mac(expand(4, device, 190, 13, 3), b"example"), other, expand(1, root=other)))


if __name__ == "__main__":
    if sys.stdout.isatty():
        raise SystemExit("pipe test vectors directly to the host test")
    sys.stdout.buffer.write(fixture())

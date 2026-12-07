import hashlib
from pathlib import Path
import struct
import subprocess
import sys
import tempfile
import unittest

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / 'tools'))
from manager_tls_registration import registration_message


class RegistrationTest(unittest.TestCase):
	def test_message(self):
		# 形式試験用の公開バイト列。証明書の構文・鍵一致は本体側で検証する。
		certificate = b'test public bytes'
		digest = hashlib.sha256(certificate).hexdigest()
		message = registration_message(certificate, 0x1122334455667788, 0x01020304, digest)
		self.assertEqual(message[:20], bytes.fromhex('4b43545201000000887766554433221104030201'))
		self.assertEqual(message[20:], bytes.fromhex(digest))
		self.assertEqual(len(message), 52)

	def test_invalid(self):
		certificate = b'test public bytes'
		digest = hashlib.sha256(certificate).hexdigest()
		for args in [(certificate, 0, 1, digest), (certificate, 1, 0, digest), (certificate, 1, 2**32, digest), (certificate, 2**64, 1, digest), (certificate, 1, 1, '00'*32), (certificate, 1, 1, digest+'0'), (b'x'*1025, 1, 1, digest), (b'', 1, 1, digest)]:
			with self.subTest(args=args[:3]):
				with self.assertRaises(ValueError):
					registration_message(*args)

	def test_cli(self):
		with tempfile.TemporaryDirectory() as d:
			root = Path(d)
			cert, out = root/'cert.der', root/'registration.bin'
			cert.write_bytes(b'test public bytes')
			digest = hashlib.sha256(cert.read_bytes()).hexdigest()
			base = [sys.executable, str(ROOT/'tools/manager_tls_registration.py'), str(cert), '--device', '0x1122334455667788', '--revision', '1', '--output', str(out), '--fingerprint']
			self.assertEqual(subprocess.run(base+['00'*32], capture_output=True).returncode, 1)
			self.assertFalse(out.exists())
			self.assertEqual(subprocess.run(base+[digest], capture_output=True).returncode, 0)
			self.assertEqual(out.read_bytes(), struct.pack('<4sB3xQI32s', b'KCTR', 1, 0x1122334455667788, 1, bytes.fromhex(digest)))
			self.assertEqual(subprocess.run(base+[digest], capture_output=True).returncode, 1)


if __name__ == '__main__':
	unittest.main()

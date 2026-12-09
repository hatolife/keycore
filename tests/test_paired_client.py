#!/usr/bin/env python3
import hashlib
from pathlib import Path
import socket
import ssl
import struct
import sys
import tempfile
import threading
import unittest
from test_manager_paired_tls_candidate import generate_ca, generate_leaf, openssl, restrict_tls

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / 'tools'))
from paired_client import PairedError, read_one


class ClientTest(unittest.TestCase):
	def test_single_record(self):
		with tempfile.TemporaryDirectory() as directory:
			root = Path(directory)
			generate_ca(root, 'ca')
			generate_leaf(root, 'registered', 'ca')
			generate_leaf(root, 'server', 'ca', True)
			ext = root / 'server.ext'
			ext.write_text(ext.read_text().replace('DNS:keycore.test', 'IP:127.0.0.1'), encoding='ascii')
			openssl(root, 'x509', '-req', '-in', 'server.csr', '-CA', 'ca.crt', '-CAkey', 'ca.key', '-set_serial', '8', '-days', '1', '-extfile', 'server.ext', '-out', 'server.crt')
			fingerprint = hashlib.sha256(ssl.PEM_cert_to_DER_cert((root / 'server.crt').read_text())).digest()
			ctx = restrict_tls(ssl.SSLContext(ssl.PROTOCOL_TLS_SERVER))
			ctx.load_cert_chain(root / 'server.crt', root / 'server.key')
			ctx.load_verify_locations(root / 'ca.crt')
			ctx.verify_mode = ssl.CERT_REQUIRED
			token = '1234567890abcdef1234567890abcdef'
			good = b'HTTP/1.1 200 OK\r\nContent-Type: application/octet-stream\r\nCache-Control: no-store\r\nConnection: close\r\nContent-Length: 6\r\n\r\n123456'
			for reply, pin, allowed in ((good, fingerprint, True), (good, b'\x11' * 32, False), (good[:-1], fingerprint, False), (good.replace(b'Content-Length: 6', b'Content-Length: 6\r\nContent-Length: 6'), fingerprint, False), (good.replace(b'200 OK', b'302 Found'), fingerprint, False), (good.replace(b'no-store', b'public'), fingerprint, False), (good.replace(b'123456', b'12345x'), fingerprint, False), (good.replace(b'123456', b'1234567\x00').replace(b'Length: 6', b'Length: 8'), fingerprint, False), (good.replace(b'123456', b'1234567').replace(b'Length: 6', b'Length: 7'), fingerprint, False), (good.replace(b'123456', b'01234567').replace(b'Length: 6', b'Length: 8'), fingerprint, True)):
				with socket.socket() as listener:
					listener.bind(('127.0.0.1', 0)); listener.listen(1); listener.settimeout(5)
					port = listener.getsockname()[1]; errors = []; requests = []; seen = []
					def serve():
						try:
							raw, _ = listener.accept()
							with raw:
								raw.settimeout(5)
								with ctx.wrap_socket(raw, server_side=True) as tls:
									data = b''
									while b'\r\n\r\n' not in data or len(data.split(b'\r\n\r\n', 1)[1]) < 16:
										chunk = tls.recv(4096)
										if not chunk:
											return
										data += chunk
									requests.append(data)
									tls.sendall(reply)
						except Exception as error:
							errors.append(error)
					worker = threading.Thread(target=serve); worker.start()
					def consume(body):
						self.assertEqual(body, reply.split(b'\r\n\r\n', 1)[1]); seen.append(body)
					try:
						args = ('127.0.0.1', port, root / 'ca.crt', pin, root / 'registered.crt', root / 'registered.key', token, 'otp', 7, consume)
						if allowed:
							read_one(*args)
							self.assertEqual(seen, [bytearray(len(reply.split(b'\r\n\r\n', 1)[1]))])
						else:
							with self.assertRaises(PairedError):
								read_one(*args)
							self.assertFalse(seen)
					finally:
						worker.join(6)
					self.assertFalse(worker.is_alive()); self.assertFalse(errors)
					if pin == fingerprint:
						self.assertEqual(len(requests), 1)
						self.assertTrue(requests[0].startswith(b'POST /api/v1/paired-otp HTTP/1.1\r\n'))
						self.assertIn(f'Origin: https://127.0.0.1:{port}\r\n'.encode(), requests[0])
						self.assertTrue(requests[0].endswith(struct.pack('<QQ', 1, 7)))
					else:
						self.assertFalse(requests)


if __name__ == '__main__':
	unittest.main()

"""0025 / 0095: disposable public registrations and TLS loopback only."""
from datetime import datetime, timedelta, timezone
import hashlib
import ipaddress
from pathlib import Path
import socket
import ssl
import sys
import tempfile
import threading
import unittest

from cryptography import x509
from cryptography.hazmat.primitives import hashes, serialization as ser
from cryptography.hazmat.primitives.asymmetric import ec
from cryptography.x509.oid import ExtendedKeyUsageOID, NameOID

from test_manager_paired_tls_candidate import generate_ca, generate_leaf, restrict_tls
sys.path.insert(0, str(Path(__file__).resolve().parents[1] / 'tools'))
from manager_device_trust import DeviceTrust, TrustError
from manager_tls_registration import registration_message
from paired_client import PairedError, read_registered
from unittest.mock import patch


def spki(key):
	return key.public_bytes(ser.Encoding.DER, ser.PublicFormat.SubjectPublicKeyInfo)


def registry(key, address, latest, now):
	public = spki(key)
	return DeviceTrust(42, address, public, hashlib.sha256(public).digest(), latest, now)


def native(authority, fixture):
	key = x509.load_pem_x509_certificate(Path(authority).read_bytes()).public_key()
	meta, data = Path(fixture).read_bytes().split(b'\n', 1)
	n, m = map(int, meta.split())
	assert 0 < n <= 1024 and 0 < m <= 72 and len(data) == n+m+52
	cert, signature, message = data[:n], data[n:n+m], data[n+m:]
	trust = registry(key, '192.168.7.1', lambda _: 1, lambda: 1800000000)
	finger = hashlib.sha256(cert).hexdigest()
	assert registration_message(cert, 42, 1, finger) == message
	trust.register(cert, 1, finger, signature)
	record = trust.borrow(42, '192.168.7.1')
	assert record.certificate == cert
	trust.revoke()
	try:
		trust.check(record)
	except TrustError:
		print('Mbed TLS individual certificate / KCTR → PC registration and revocation PASS')
		return
	raise AssertionError('stale registration')


class TestTrust(unittest.TestCase):
	def setUp(self):
		self.ip = '127.0.0.1'
		self.clock = datetime.now(timezone.utc).replace(microsecond=0)
		self.time, self.revision = int(self.clock.timestamp()), 1
		self.authority = ec.generate_private_key(ec.SECP256R1())
		self.device = ec.generate_private_key(ec.SECP256R1())
		self.trust = registry(self.authority.public_key(), self.ip, lambda _: self.revision, lambda: self.time)
		name = x509.Name([x509.NameAttribute(NameOID.COMMON_NAME, 'KeyCore-000000000000002a')])
		self.cert = (x509.CertificateBuilder().subject_name(name).issuer_name(name)
			.public_key(self.device.public_key()).serial_number(3)
			.not_valid_before(self.clock - timedelta(minutes=1)).not_valid_after(self.clock + timedelta(hours=1))
			.add_extension(x509.BasicConstraints(False, None), True)
			.add_extension(x509.KeyUsage(True, False, False, False, False, False, False, False, False), True)
			.add_extension(x509.ExtendedKeyUsage([ExtendedKeyUsageOID.SERVER_AUTH]), False)
			.add_extension(x509.SubjectAlternativeName([x509.IPAddress(ipaddress.IPv4Address(self.ip))]), False)
			.sign(self.device, hashes.SHA256()))

	def registration(self, rev=1, signer=None):
		data = self.cert.public_bytes(ser.Encoding.DER)
		finger = hashlib.sha256(data).hexdigest()
		message = registration_message(data, 42, rev, finger)
		return data, rev, finger, (signer or self.authority).sign(message, ec.ECDSA(hashes.SHA256()))

	def test_independent_pins_and_epochs(self):
		data, rev, fp, signature = self.registration()
		with self.assertRaises(TrustError):
			DeviceTrust(42, self.ip, spki(self.authority.public_key()), bytes(32), lambda _: 1, lambda: self.time)
		for args in [self.registration(signer=self.device), self.registration(2), (data, rev, fp, signature[:-1]),
		             (data, rev, 'aa'*32, signature), (data, 2, fp, signature)]:
			with self.assertRaises(ValueError):
				self.trust.register(*args)
		self.trust.register(*self.registration())
		first = self.trust.borrow(42, self.ip)
		with self.assertRaises(TrustError):
			self.trust.borrow(43, self.ip)
		with self.assertRaises(TrustError):
			self.trust.borrow(42, '127.0.0.2')
		self.revision = 3
		with self.assertRaises(TrustError):
			self.trust.check(first)
		self.revision = 2
		with self.assertRaises(TrustError):
			self.trust.register(*self.registration(2))
		self.revision = 3
		self.trust.register(*self.registration(3))
		with self.assertRaises(TrustError):
			self.trust.check(first)
		self.trust.revoke()
		with self.assertRaises(TrustError):
			self.trust.register(*self.registration(3))

	def test_unavailable_time_or_revocation(self):
		for first, second in [(1, self.time-1), (1, self.time+3600), (None, self.time), (1, None)]:
			trust = registry(self.authority.public_key(), self.ip, lambda _: self.revision, lambda: self.time)
			trust.register(*self.registration())
			old = trust.borrow(42, self.ip)
			original = self.time
			self.revision, self.time = first, second
			with self.assertRaises(TrustError):
				trust.check(old)
			self.revision, self.time = 1, original
			with self.assertRaises(TrustError):
				trust.check(old)

	def test_live_tls(self):
		with tempfile.TemporaryDirectory() as tmp:
			root = Path(tmp)
			generate_ca(root, 'ca')
			generate_leaf(root, 'registered', 'ca')
			(root/'server.crt').write_bytes(self.cert.public_bytes(ser.Encoding.PEM))
			(root/'server.key').write_bytes(self.device.private_bytes(ser.Encoding.PEM, ser.PrivateFormat.PKCS8, ser.NoEncryption()))
			ctx = restrict_tls(ssl.SSLContext(ssl.PROTOCOL_TLS_SERVER))
			ctx.load_cert_chain(root/'server.crt', root/'server.key')
			ctx.load_verify_locations(root/'ca.crt')
			ctx.verify_mode = ssl.CERT_REQUIRED
			self.trust.register(*self.registration())
			for state in ('ok', 'deadline', 'backwards', 'revoke'):
				clock = [100]
				with socket.socket() as sock, patch('paired_client.monotonic_ns', side_effect=lambda: clock[0]):
					sock.bind((self.ip, 0)); sock.listen(1); sock.settimeout(5)
					seen, errors = [], []
					def serve():
						try:
							with sock.accept()[0] as raw:
								raw.settimeout(5)
								with ctx.wrap_socket(raw, server_side=True) as tls:
									msg = b''
									while b'\r\n\r\n' not in msg or len(msg.split(b'\r\n\r\n', 1)[1]) < 16:
										part = tls.recv(4096)
										if not part:
											raise IOError('short request')
										msg += part
									if state == 'revoke':
										self.trust.revoke()
									elif state == 'deadline':
										clock[0] += 5_000_000_000
									elif state == 'backwards':
										clock[0] -= 1
									else:
										clock[0] += 4_999_999_999
									tls.sendall(b'HTTP/1.1 200 OK\r\nContent-Type: application/octet-stream\r\n'
									            b'Cache-Control: no-store\r\nConnection: close\r\nContent-Length: 6\r\n\r\n123456')
						except Exception as exc:
							errors.append(exc)
					thread = threading.Thread(target=serve); thread.start()
					def consume(data):
						self.assertEqual(data, b'123456')
						seen.append(data)
					try:
						args = (self.trust, 42, self.ip, sock.getsockname()[1], root/'registered.crt',
						        root/'registered.key', '1234567890abcdef'*2, 'otp', 7, consume)
						if state != 'ok':
							with self.assertRaises(TrustError if state == 'revoke' else PairedError):
								read_registered(*args)
							self.assertFalse(seen)
						else:
							read_registered(*args)
							self.assertEqual(seen, [bytearray(6)])
					finally:
						thread.join(6)
					self.assertFalse(thread.is_alive())
					self.assertFalse(errors)


if __name__ == '__main__':
	if sys.argv[1:2] == ['--native']:
		native(*sys.argv[2:])
	else:
		unittest.main()

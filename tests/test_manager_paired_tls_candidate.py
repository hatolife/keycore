#!/usr/bin/env python3
"""Paired候補の相互TLSを独立したホスト環境で評価する。製品TLSの試験ではない。"""
import hashlib
from pathlib import Path
import socket
import ssl
import subprocess
import tempfile
import threading
import unittest


def openssl(root, *args):
	subprocess.run(['openssl', *args], cwd=root, check=True, stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)


def generate_ca(root, name):
	openssl(root, 'req', '-new', '-x509', '-newkey', 'ec', '-pkeyopt', 'ec_paramgen_curve:prime256v1', '-nodes', '-days', '1', '-subj', '/CN=' + name, '-keyout', name + '.key', '-out', name + '.crt', '-addext', 'basicConstraints=critical,CA:TRUE', '-addext', 'keyUsage=critical,keyCertSign,cRLSign')


def generate_leaf(root, name, ca, server=False):
	openssl(root, 'req', '-new', '-newkey', 'ec', '-pkeyopt', 'ec_paramgen_curve:prime256v1', '-nodes', '-subj', '/CN=' + name, '-keyout', name + '.key', '-out', name + '.csr')
	ext = 'basicConstraints=critical,CA:FALSE\nkeyUsage=critical,digitalSignature\nextendedKeyUsage=clientAuth\n'
	if server:
		ext = 'basicConstraints=critical,CA:FALSE\nkeyUsage=critical,digitalSignature\nextendedKeyUsage=serverAuth\nsubjectAltName=DNS:keycore.test\n'
	(root / (name + '.ext')).write_text(ext, encoding='ascii')
	openssl(root, 'x509', '-req', '-in', name + '.csr', '-CA', ca + '.crt', '-CAkey', ca + '.key', '-set_serial', str({'server': 1, 'registered': 2, 'unknown': 3, 'foreign': 4}[name]), '-days', '1', '-extfile', name + '.ext', '-out', name + '.crt')


def restrict_tls(context):
	context.minimum_version = ssl.TLSVersion.TLSv1_2
	context.maximum_version = ssl.TLSVersion.TLSv1_2
	context.set_ciphers('ECDHE-ECDSA-AES128-GCM-SHA256')
	context.options |= ssl.OP_NO_TICKET
	return context


def exchange(root, client, registered, server_name='keycore.test'):
	# 証明書の検証と登録情報の一致は別の判定にする。
	server = restrict_tls(ssl.SSLContext(ssl.PROTOCOL_TLS_SERVER))
	server.load_cert_chain(root / 'server.crt', root / 'server.key')
	server.load_verify_locations(root / 'ca.crt')
	server.verify_mode = ssl.CERT_REQUIRED
	peer = restrict_tls(ssl.create_default_context(cafile=str(root / 'ca.crt')))
	if client:
		peer.load_cert_chain(root / (client + '.crt'), root / (client + '.key'))
	result = []
	with socket.socket() as listener:
		listener.bind(('127.0.0.1', 0))
		listener.listen(1)
		listener.settimeout(5)
		def serve():
			try:
				raw, _ = listener.accept()
				with raw:
					raw.settimeout(5)
					with server.wrap_socket(raw, server_side=True) as tls:
						cert = tls.getpeercert(binary_form=True)
						admitted = hashlib.sha256(cert).digest() in registered
						result.append(admitted)
						# 実データは使用せず、許否だけを通知する。
						tls.sendall(b'1' if admitted else b'0')
			except (OSError, ssl.SSLError):
				result.append(False)
		worker = threading.Thread(target=serve)
		worker.start()
		try:
			with socket.create_connection(listener.getsockname(), timeout=5) as raw:
				with peer.wrap_socket(raw, server_hostname=server_name) as tls:
					response = tls.recv(1)
		except (OSError, ssl.SSLError):
			response = b''
		finally:
			worker.join(6)
			if worker.is_alive():
				raise RuntimeError('TLS server did not finish')
	if len(result) != 1:
		raise RuntimeError('missing TLS server result')
	return result[0], response


class PairedTlsCandidateTest(unittest.TestCase):
	def test_registered_peer_and_revocation(self):
		with tempfile.TemporaryDirectory() as directory:
			root = Path(directory)
			for ca in ('ca', 'other-ca'):
				generate_ca(root, ca)
			for name, ca in (('server', 'ca'), ('registered', 'ca'), ('unknown', 'ca'), ('foreign', 'other-ca')):
				generate_leaf(root, name, ca, name == 'server')
			der = ssl.PEM_cert_to_DER_cert((root / 'registered.crt').read_text(encoding='ascii'))
			registered = {hashlib.sha256(der).digest()}
			self.assertEqual(exchange(root, 'registered', registered), (True, b'1'))
			self.assertEqual(exchange(root, 'unknown', registered), (False, b'0'))
			self.assertEqual(exchange(root, 'registered', set()), (False, b'0'))
			self.assertEqual(exchange(root, 'foreign', registered), (False, b''))
			self.assertEqual(exchange(root, None, registered), (False, b''))
			self.assertEqual(exchange(root, 'registered', registered, 'wrong.test'), (False, b''))


if __name__ == '__main__':
	unittest.main()

"""OpenSSL側だけがクライアントの鍵を持つ。実ネットワークへは接続しない。"""
import argparse
import hashlib
import os
from pathlib import Path
import signal
import ssl
import struct
import subprocess
import sys
import tempfile
import time
from cryptography.hazmat.primitives import serialization
from cryptography.hazmat.primitives.asymmetric import ec

sys.path.insert(0, str(Path(__file__).resolve().parents[1]/'arm_vault_tls'))
from identities import identities

SUCCESS = (1, 23, 27, 28)


def check(value, message):
	if not value:
		raise ValueError(message)


def certificate(data):
	n, = struct.unpack('<I', data[:4])
	check(1 <= n <= 768, 'test certificate length')
	return data[4:4+n]


def context(path, ca, pair):
	ctx = ssl.SSLContext(ssl.PROTOCOL_TLS_CLIENT)
	ctx.minimum_version = ctx.maximum_version = ssl.TLSVersion.TLSv1_2
	ctx.set_ciphers('ECDHE-ECDSA-AES128-GCM-SHA256')
	ctx.set_ecdh_curve('prime256v1')
	ctx.load_verify_locations(cadata=ca)
	if pair:
		key = ec.derive_private_key(int.from_bytes(pair[-32:], 'big'), ec.SECP256R1())
		pem = serialization.Encoding.PEM
		with path.open('xb') as output:
			output.write(ssl.DER_cert_to_PEM_cert(certificate(pair)).encode())
			output.write(key.private_bytes(pem, serialization.PrivateFormat.PKCS8, serialization.NoEncryption()))
		ctx.load_cert_chain(path)
		path.unlink()
	return ctx


def make_request(n, token):
	host = 'keycore.test' if n != 5 else 'other.test'
	origin = 'https://keycore.test' if n != 6 else 'http://keycore.test'
	path = 'paired-otp' if n == 9 else 'paired-password'
	csrf = token.decode()
	header = (f'POST /api/v1/{path} HTTP/1.1\r\nHost: {host}\r\nOrigin: {origin}\r\n'
		f'X-KeyCore-CSRF: {csrf}\r\nContent-Type: application/octet-stream\r\nContent-Length: 16\r\n\r\n')
	request = header.encode()+struct.pack('<QQ', 0 if n == 10 else 1, 8 if n == 8 else 7)
	return request+request if n == 11 else request


class Client:
	def __init__(self, ctx, n, token):
		self.rx, self.tx = ssl.MemoryBIO(), ssl.MemoryBIO()
		self.tls = ctx.wrap_bio(self.rx, self.tx, server_hostname='keycore.test')
		self.n, self.token = n, token
		self.ready = self.closed = self.attempted = False
		self.queue = bytearray()
		self.reply = bytearray()
		self.count = 0

	def advance(self, wire=b''):
		if wire:
			self.rx.write(wire)
		try:
			if not self.ready:
				self.tls.do_handshake()
				check(self.tls.cipher()[0] == 'ECDHE-ECDSA-AES128-GCM-SHA256', 'unexpected suite')
				self.ready = True
				self.queue.extend(self.tx.read())
				request = make_request(self.n, self.token)
				for part in ([request[:5], request[5:-11], request[-11:]] if self.n == 27 else [request]):
					check(self.tls.write(part) == len(part), 'client write')
				body = bytearray(self.tx.read())
				if self.n == 4:
					body[-1] ^= 1
				if self.n == 12:
					body = body[:9]
				self.queue.extend(body)
				self.attempted = True
			while self.ready and not self.closed:
				data = self.tls.read(4096)
				if not data:
					self.closed = True
					break
				self.reply.extend(data)
		except ssl.SSLWantReadError:
			pass
		self.queue.extend(self.tx.read())

	def send(self, out):
		if not self.queue:
			self.advance()
		check(self.queue or (self.n == 12 and self.attempted), 'unanticipated receive')
		self.count += 1
		width = (1+(self.count % 23)) if self.n == 27 else 1008
		piece = self.queue[:width]
		del self.queue[:width]
		out.write(f'{len(piece):04x}'.encode()+piece.hex().encode())
		out.flush()

	def verify(self, ok, secret):
		check(ok == (self.n in SUCCESS), 'unexpected permission')
		if ok:
			check(self.ready and self.closed, 'missing TLS close_notify')
			head, sep, body = self.reply.partition(b'\r\n\r\n')
			check(sep and head.startswith(b'HTTP/1.1 200 OK\r\n') and b'Content-Length: 256\r\n' in head, 'response header')
			check(b'Cache-Control: no-store\r\n' in head and body == secret, 'response mismatch')
		else:
			check(not self.reply, 'denied response')


def inspect(proc, contexts, tokens, secret):
	received = 0
	client = None
	total, largest = 0, 0
	def expired(*_):
		raise TimeoutError('relay stalled')
	signal.signal(signal.SIGALRM, expired)
	signal.alarm(300)
	while True:
		line = proc.stdout.readline(2048)
		check(line and line.endswith(b'\n'), f'open test {received+1} failed')
		line = line[:-1]
		if line == b'OK':
			break
		if line.startswith(b'B'):
			n = int(line[1:],16)
			check(not client and n == received+1, 'session order')
			signal.alarm(240)
			token = tokens[32*(n-1):32*n]
			client = Client(contexts[n if n in (2,3) else 1], n, tokens[:32] if n == 7 else token)
		elif line == b'R':
			client.send(proc.stdin)
		elif line.startswith(b'T'):
			wire = bytes.fromhex(line[1:].decode())
			check(0 < len(wire) <= 1008 and token not in wire and secret not in wire, 'relay frame')
			client.advance(wire)
			total += len(wire)
			largest = max(largest, len(wire))
		elif line in (b'C',b'D'):
			client.verify(line == b'C', secret)
			received += 1
			client = None
		else:
			raise ValueError('unknown control message')
	signal.alarm(0)
	check(received == 28 and not client and proc.wait(timeout=10) == 0, 'incomplete execution')
	print(f'Paired HTTPS / OpenSSL: 4 single-record reads and 24 denials, output {total} bytes, largest {largest} PASS')


def run(executable):
	blob = identities(extra=True)
	ca = certificate(blob[132:904])
	regular = blob[1708:2512]
	other = blob[2512:]
	tokens, secret = os.urandom(16*28).hex().encode(), os.urandom(256)
	test = blob[:68]+blob[132:1708]+hashlib.sha256(certificate(regular)).digest()+tokens+secret
	check(len(test) == 2828 and len(other) == 804, 'invalid fixture')
	with tempfile.TemporaryDirectory() as tmp:
		path = Path(tmp)/'identity.pem'
		contexts = {i:context(path,ca,pair) for i,pair in enumerate((regular,other,None),1)}
		before = time.monotonic()
		with subprocess.Popen([executable], stdin=subprocess.PIPE,stdout=subprocess.PIPE) as proc:
			try:
				proc.stdin.write(test)
				proc.stdin.flush()
				inspect(proc,contexts,tokens,secret)
			finally:
				proc.kill()
		print(f'Elapsed for the complete process {time.monotonic()-before:.2f} s')


if __name__ == '__main__':
	os.umask(0o077)
	parser = argparse.ArgumentParser(description=__doc__)
	parser.add_argument('executable')
	run(parser.parse_args().executable)

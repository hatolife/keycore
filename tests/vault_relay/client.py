"""OpenSSL側だけがクライアントの鍵を持つ。実ネットワークへは接続しない。"""
import argparse
from contextlib import nullcontext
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
from anchors import Anchors

SUCCESS = (1, 23, 27, 28)


def check(value, message):
	if not value:
		raise ValueError(message)


def certificate(data):
	n, = struct.unpack('<I', data[:4])
	check(1 <= n <= 768, 'test certificate length')
	return data[4:4+n]


def write_pair(path, pair, include_cert=True):
	key = ec.derive_private_key(int.from_bytes(pair[-32:], 'big'), ec.SECP256R1())
	pem = serialization.Encoding.PEM
	with path.open('xb') as output:
		if include_cert:
			output.write(ssl.DER_cert_to_PEM_cert(certificate(pair)).encode())
		output.write(key.private_bytes(pem, serialization.PrivateFormat.PKCS8, serialization.NoEncryption()))


def context(path, ca, pair):
	ctx = ssl.SSLContext(ssl.PROTOCOL_TLS_CLIENT)
	ctx.minimum_version = ctx.maximum_version = ssl.TLSVersion.TLSv1_2
	ctx.set_ciphers('ECDHE-ECDSA-AES128-GCM-SHA256')
	ctx.set_ecdh_curve('prime256v1')
	ctx.load_verify_locations(cadata=ca)
	if pair:
		write_pair(path, pair)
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

	def send(self, out, arm):
		if not self.queue:
			self.advance()
		check(self.queue or (self.n == 12 and self.attempted), 'unanticipated receive')
		self.count += 1
		# QEMUの標準入力では長さと16進表現を合わせて1回256文字以内に抑える。
		width = (1+(self.count % 23)) if self.n == 27 else (126 if arm else 1008)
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


def inspect(proc, contexts, tokens, secret, arm, peers, services=False):
	late = peers and peers.fault != 'lost'
	order = [29] if late else list(range(1,30 if peers else 29))
	known = [tokens[i:i+32] for i in range(0,len(tokens),32)]
	active = set()
	started = time.monotonic()
	metrics = {}
	names = (b'relay_ns_stack', b'relay_stack', b'relay_heap', b'relay_extent', b'relay_session', b'relay_owner')
	if peers:
		names += (b'relay_anchor_calls',b'relay_nested_calls')
	if services:
		names += (b'cmse_trial', b'cmse_i2c', b'counter_revision', b'ledger_revision',
			b'live_before_fido', b'fido_allocations')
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
		key, sep, value = line.partition(b'=')
		if peers and line[:1] in (b'X',b'x',b'Y',b'y'):
			peers.transfer(line,proc.stdin,secret,known)
			if client and client.ready:
				active.add(line[:1].lower())
			continue
		if arm and sep and key in names+(b'failed_check', b'tls_error', b'at_line'):
			check(key not in metrics and len(value) <= 10 and value.isdigit(), 'invalid metric')
			metrics[key] = int(value)
			print(key.decode(), metrics[key], flush=True)
		elif line.startswith(b'B'):
			n = int(line[1:],16)
			check(not client and received < len(order) and n == order[received], 'session order')
			signal.alarm(240)
			started = time.monotonic()
			active.clear()
			token = known[n-1]
			client = Client(contexts[n if n in (2,3) else 1], n, tokens[:32] if n == 7 else token)
		elif line == b'R':
			client.send(proc.stdin, arm)
		elif line.startswith(b'T'):
			wire = bytes.fromhex(line[1:].decode())
			check(0 < len(wire) <= 1008 and token not in wire and secret not in wire, 'relay frame')
			client.advance(wire)
			total += len(wire)
			largest = max(largest, len(wire))
		elif line in (b'C',b'D'):
			client.verify(line == b'C', secret)
			if peers and (n in SUCCESS or late):
				check(active == {b'x',b'y'}, 'both anchor connections must take part in this request')
				print(f'test {n} response {time.monotonic()-started:.3f} s', flush=True)
			received += 1
			client = None
		else:
			raise ValueError('unknown control message')
	signal.alarm(0)
	check(received == len(order) and not client and proc.wait(timeout=10) == 0, 'incomplete execution')
	if arm:
		check(set(metrics) == set(names) and metrics[b'relay_owner'] == (5 if late else 18), 'unexpected owner history')
		if peers:
			check(0 < metrics[b'relay_nested_calls'] < metrics[b'relay_anchor_calls'], 'missing nested callback')
		check(0 < metrics[b'relay_ns_stack'] <= 6144, 'unprotected stack')
		check(0 < metrics[b'relay_stack'] <= 14336 and 0 < metrics[b'relay_session'] <= 8192, 'protected RAM')
		check(0 < metrics[b'relay_heap'] <= metrics[b'relay_extent'] <= (61440 if peers else 20480), 'protected allocator')
		if services:
			expected = {'lost': (1, 2663, 2), 'revoke': (19, 1771, 1), 'delay': (26, 2663, 2)}
			check((metrics[b'cmse_trial'], metrics[b'cmse_i2c'], metrics[b'counter_revision']) ==
				expected[peers.fault] and metrics[b'ledger_revision'] == 3, 'FIDO result')
			check(0 < metrics[b'live_before_fido'] < metrics[b'relay_heap'] and metrics[b'fido_allocations'] > 0,
				'no shared pool use')
	if peers:
		peers.verify()
	good = len(set(order).intersection(SUCCESS))
	print(f'Paired HTTPS / OpenSSL: reads {good}, denials {received-good}, output {total} bytes, largest {largest} PASS')


def run(executable, arm, anchors, fault, services=False):
	blob = identities(extra=True)
	ca = certificate(blob[132:904])
	regular = blob[1708:2512]
	other = blob[2512:]
	tokens, secret = os.urandom(16*(29 if anchors else 28)).hex().encode(), os.urandom(256)
	test = blob[:68]+blob[132:1708]+hashlib.sha256(certificate(regular)).digest()+tokens+secret
	group = Anchors(anchors,fault) if anchors else nullcontext()
	with tempfile.TemporaryDirectory() as tmp, group as peers:
		if peers:
			test += peers.start(tmp,identities,certificate,write_pair)
		check(len(test) == (6080 if peers else 2828) and len(other) == 804, 'invalid fixture')
		path = Path(tmp)/'identity.pem'
		contexts = {i:context(path,ca,pair) for i,pair in enumerate((regular,other,None),1)}
		before = time.monotonic()
		command = [executable]
		if arm:
			source = Path(tmp)/'input.bin'
			source.write_bytes(test)
			command = ['qemu-system-arm','-M','mps2-an505','-cpu','cortex-m33','-display','none',
				'-serial','none','-monitor','none','-nic','none','-chardev','stdio,id=test,signal=off',
				'-semihosting-config','enable=on,target=native,chardev=test','-kernel','secure.elf',
				'-device','loader,file=ns.elf','-device',f'loader,file={source},addr=0x101a0000,force-raw=on']
		with subprocess.Popen(command, stdin=subprocess.PIPE,stdout=subprocess.PIPE) as proc:
			try:
				if not arm:
					proc.stdin.write(test)
					proc.stdin.flush()
				inspect(proc,contexts,tokens,secret,arm,peers,services)
			finally:
				proc.kill()
		print(f'Elapsed for the complete process {time.monotonic()-before:.2f} s')


if __name__ == '__main__':
	os.umask(0o077)
	parser = argparse.ArgumentParser(description=__doc__)
	parser.add_argument('executable', nargs='?')
	parser.add_argument('--arm', action='store_true')
	parser.add_argument('--anchors')
	parser.add_argument('--services', action='store_true')
	args = parser.parse_args()
	if args.services and not (args.arm and args.anchors):
		parser.error('--services requires --arm and --anchors')
	if bool(args.executable) == args.arm:
		parser.error('supply either a host executable or --arm')
	for fault in (('lost','revoke','delay') if args.anchors else (None,)):
		run(args.executable, args.arm, args.anchors, fault, args.services)

"""0131。試験用の2つの保存先をそれぞれ別のプロセスで起動する。"""
from contextlib import ExitStack
import hashlib
from pathlib import Path
import socket
import sqlite3
import ssl
import struct
import subprocess


def require(value):
	if not value:
		raise ValueError('invalid anchor test result')


class Anchors:
	def __init__(self, binary, fault):
		self.binary, self.fault = Path(binary).resolve(), fault
		self.peers, self.volume = {}, [0,0]
		self.cleanup = ExitStack()

	def __enter__(self):
		return self

	def __exit__(self, *args):
		self.cleanup.close()

	def start(self, tmp, identities, cert, write_pair):
		material = bytearray()
		for index,name in enumerate(('files','owner')):
			source = identities()
			base = Path(tmp)/name
			base.mkdir(mode=0o700)
			ca, server, client = source[132:904], source[904:1708], source[1708:2512]
			for filename, data in (('ca.crt',ca), ('server.crt',server), ('registered.crt',client)):
				(base/filename).write_text(ssl.DER_cert_to_PEM_cert(cert(data)))
			write_pair(base/'server.key',server,False)
			material.extend(ca+client+hashlib.sha256(cert(server)).digest())
			sock,child = socket.socketpair()
			self.cleanup.callback(sock.close)
			sock.settimeout(30)
			with child:
				proc = self.cleanup.enter_context(subprocess.Popen([self.binary,name,self.fault],
					cwd=base,stdin=child,stdout=subprocess.PIPE))
			self.cleanup.callback(proc.kill)
			self.peers[index] = (name,base,sock,proc)
		require(len(material) == 3216)
		return bytes(material)+struct.pack('<I', ('revoke','lost','delay').index(self.fault))

	def transfer(self, line, out, secret, tokens):
		index = 0 if line[:1] in (b'X', b'x') else 1
		sock = self.peers[index][2]
		raw = bytes.fromhex(line[1:].decode())
		if line[:1] in (b'X', b'Y'):
			require(1 <= len(raw) <= 512 and secret not in raw and all(t not in raw for t in tokens))
			sock.sendall(raw)
		else:
			require(len(raw) == 1 and 0 < raw[0] <= 126)
			raw = sock.recv(raw[0])
			out.write(f'{len(raw):02x}'.encode()+raw.hex().encode())
			out.flush()
		self.volume[index] += len(raw)

	def verify(self):
		for i,(name,base,sock,proc) in self.peers.items():
			sock.close()
			result = proc.communicate(timeout=10)[0].split()
			require(proc.returncode == 0 and len(result) == 2 and all(p.isdigit() for p in result))
			reads, writes = map(int,result)
			expected = (2 if not i else 19 if self.fault == 'lost' else 5)
			require(reads > 0 and writes == expected)
			db = sqlite3.connect((base/'anchor.sqlite').as_uri()+'?mode=ro',uri=True)
			try:
				rows = db.execute('SELECT generation,object,purpose,virgin,revision,remaining,length(tag) FROM local').fetchall()
				require(rows == [(1,i+1,1 if i else 3,0,expected,500-expected,32)])
				require(db.execute('PRAGMA integrity_check').fetchall() == [('ok',)])
			finally:
				db.close()
			print(f'{name} {self.fault}: {reads} reads, {writes} commits, {self.volume[i]} TLS bytes PASS')

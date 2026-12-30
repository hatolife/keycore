"""Python-FIDO2が生成したCTAP2 getAssertionを隔離試験に渡す。"""
import hashlib
import os
import sys
from fido2 import cbor
from fido2.ctap2 import Ctap2, PinProtocolV2


def sha(data):
	return hashlib.sha256(data).digest()


def command(rp, client, credential, token=None, options=None):
	class Encoded(Exception):
		pass

	class Sink:
		def send_cbor(self, cmd, body, **kwargs):
			assert cmd == 2
			raise Encoded(bytes([cmd])+cbor.encode(body))

	v2 = PinProtocolV2()
	proof = {} if token is None else dict(pin_uv_protocol=v2.VERSION, pin_uv_param=v2.authenticate(token, client))
	try:
		Ctap2.get_assertion(Sink(), rp, client, [{'type': 'public-key', 'id': credential}], options=options, **proof)
	except Encoded as result:
		return result.args[0]
	raise AssertionError('expected the encoded request')


def frame(request):
	return len(request).to_bytes(2, 'little')+request


def vectors():
	token = os.urandom(32)
	client = sha(os.urandom(32))
	rp, cred = 'example.test', os.urandom(32)
	yield token
	for size in (16, 23, 24, 32, 255, 256, 1023):
		for site in ('a.io', 'm1.domain.test', 'a'*20+'.io', 'a'*21+'.io', ('a'*63+'.')*3+'z'*61):
			identity = os.urandom(size)
			for proof, options in ((False, None), (False, {}), (False, {'up': True}), (False, {'uv': False}),
					(False, {'up': True, 'uv': False}), (True, None), (True, {}), (True, {'up': True})):
				request = command(site, client, identity, token if proof else None, options)
				yield bytes([1+proof])+frame(request)+sha(site.encode())+sha(identity)+client+sha(request)

	request = command(rp, client, cred, token)
	plain = command(rp, bytes([42])*32, bytes([54])*32)
	fields = cbor.decode(plain[1:])
	uv = cbor.decode(request[1:])
	descriptor = fields[3][0]

	def change(key, value):
		return b'\x02'+cbor.encode({**fields, key: value})

	def invalid():
		for site in ('', 'example', '.invalid', 'a..test', 'a.b.', 'a.com.', 'A.test', 'ab--cd.io', 'xn--idn.test',
				'-a.test', 'a-.test', 'a.1', '1.2.3.4', 'a.0x12', 'a.io:80', 'a@b.co', 'a\0b.tv', 'a_b.test',
				'a b.test', '日本語.test', 'a'*64+'.test', ('a'*63+'.')*3+'z'*62, True, b'bad.test'):
			yield change(1, site)
		for value in (b'1'*31, b'1'*33, bytes(32), 'x'*32, [], -1):
			yield change(2, value)
		for value in ([], [descriptor, descriptor], [{'id':cred}], [{'type':'public-key'}], [{'id':cred, 'type':'private'}],
				descriptor, 'a', [{**descriptor, 'transports':['usb']}], [{**descriptor, 'id':bytes(15)}],
				[{**descriptor, 'id':bytes(1024)}], [{**descriptor, 'id':'a'*32}]):
			yield change(3, value)
		for value in (1, [], {'up':False}, {'uv':True}, {'rk':True}, {'up':1}, {'uv':0},
				{'up':True, 'uv':True}, {'up':True, 'x':False}, {'up':False, 'uv':False}):
			yield change(5, value)
		for key in (0, 4, 6, 7, 8, 9, 10, 11):
			yield change(key, {})
		for key in (1, 2, 3, 6, 7):
			yield b'\x02'+cbor.encode({k:v for k,v in uv.items() if k != key})
		for value in (1, 3, '2', -1, False):
			yield b'\x02'+cbor.encode({**uv, 7:value})
		for value in (b'', bytes(16), bytes(31), bytes(33), 'x'*32):
			yield b'\x02'+cbor.encode({**uv, 6:value})
		yield command(rp, client, cred, token, {'uv':False})
		yield plain.replace(cbor.encode(fields[2]), b'\xf6')
		yield plain+b'\x00'
		yield b'\x01'+plain[1:]
		yield b'\x02\xa4\x01\x61a'+plain[2:]
		yield b'\x02\xbf'+plain[2:]+b'\xff'
		yield b'\x02\xa3'+cbor.encode(2)+cbor.encode(client)+cbor.encode(1)+cbor.encode(rp)+cbor.encode(3)+cbor.encode([descriptor])
		yield plain.replace(cbor.encode(descriptor), b'\xa2dtypejpublic-keybid'+cbor.encode(descriptor['id']))
		yield plain.replace(cbor.encode(descriptor), b'\xa2bid'+cbor.encode(descriptor['id'])+b'bid'+cbor.encode(descriptor['id']))
		for old,new in ((b'\xa3',b'\xb8\x03'), (b'\x01',b'\x18\x01'), (b'lexample', b'\x78\x0cexample'),
				(b'X ',b'Y\0 '), (b'X ',b'_X '), (b'X ',b'['+b'\xff'*8), (b'X ',b'Z'+b'\xff'*4),
				(b'\x81\xa2',b'\x98\x01\xa2'), (b'bid',b'x\x02id'), (b'jpublic',b'x\x0apublic')):
			yield plain.replace(old, new, 1)
		yield b'\x02\xa3\x01'+b'\x81'*1300
		yield b'\x02'+b'\x00'*1384

	for case in invalid():
		assert len(case) <= 1385
		yield b'\x00'+frame(case)
	for key in (2,6):
		for pos in range(32):
			corrupt = bytearray(uv[key])
			corrupt[pos] ^= 1
			yield b'\x03'+frame(b'\x02'+cbor.encode({**uv,key:bytes(corrupt)}))


if __name__ == '__main__':
	if sys.stdout.isatty():
		raise SystemExit('pipe test data directly to the test')
	for data in vectors():
		sys.stdout.buffer.write(data)

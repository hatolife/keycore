"""0132。Python-FIDO2でCTAP2の登録要求を生成する。一時データは試験器にだけ渡す。"""
import os
import sys

from fido2 import cbor
from fido2.ctap2 import Ctap2, PinProtocolV2

from assertion_vectors import frame, sha

ES256 = {'type': 'public-key', 'alg': -7}


def descriptor(identifier):
	return {'type': 'public-key', 'id': identifier}


def create(rp, user, client, token, exclude=None, options=None, protected=False, names=False):
	class Encoded(Exception):
		pass

	class Sink:
		def send_cbor(self, cmd, body, **kwargs):
			assert cmd == 1
			raise Encoded(bytes([cmd])+cbor.encode(body))

	v2 = PinProtocolV2()
	site, account = {'id': rp}, {'id': user}
	if names:
		site.update(name='認証試験', icon='https://example.test/rp.png')
		account.update(name='利用者', displayName='テスト用 🔑', icon='https://example.test/avatar.png')
	try:
		Ctap2.make_credential(Sink(), client, site, account, [ES256],
			exclude_list=None if exclude is None else list(map(descriptor, exclude)),
			extensions={'credProtect': 3} if protected else None, options=options,
			pin_uv_param=v2.authenticate(token, client), pin_uv_protocol=v2.VERSION)
	except Encoded as result:
		return result.args[0]
	raise AssertionError('expected encoded request')


def vectors():
	token, client, first, second = (os.urandom(32) for _ in range(4))
	site = 'enroll.test'
	yield token
	def accepted(rp, user, exclude=None, options=None, ext=False, names=False):
		payload = create(rp, user, client, token, exclude, options, ext, names)
		assert len(payload) <= 1024
		items = exclude or []
		return (b'\x01'+frame(payload)+sha(rp.encode())+client+sha(payload)+
			bytes([len(user), len(items), ext])+user+b''.join(map(sha, items)))

	for rp in ['x.io', site, 'a'*20+'.io', 'a'*21+'.io', ('x'*63+'.')*3+'z'*61]:
		for size in (1, 23, 24, 32, 64):
			for ix, opts in enumerate([None, {}, {'up': True}, {'rk': False}, {'rk': False, 'up': True}]):
				for protect in (False, True):
					yield accepted(rp, os.urandom(size), [first, second][:ix] if ix else None, opts, protect, ix%2==1)
	for length in (16, 23, 24, 160, 255, 256):
		yield accepted(site, first, [os.urandom(length)])
	yield accepted(site, bytes(64), [os.urandom(160) for _ in range(4)], ext=True)
	yield accepted(site, first, [])
	overhead = len(create(site, first, client, token, [bytes(256)]))-256
	yield accepted(site, first, [bytes(1024-overhead)])
	# バイト列を置換する検査で、対象の並びが手前の乱数に混ざらないようにする。
	first, second, client = (bytes([n])*32 for n in (55, 87, 33))
	simple = create(site, first, client, token)
	full = create(site, first, client, token, [second], {'rk': False, 'up': True}, True, True)
	fields = cbor.decode(simple[1:])
	p = cbor.decode(full[1:])

	def replace(values):
		return b'\x01'+cbor.encode({**fields, **values})
	def invalid():
		for k in fields:
			yield b'\x01'+cbor.encode({i:v for i,v in fields.items() if i!=k})
		for k,values in {
			1:[None, bytes(31), bytes(33), bytes(32), 'a'*32],
			2:[None, site, {}, {'id': 'a'}, {'id': site.upper()}, {'id': 'test..io'}, {'id': '-a.example'},
				{'id': b'enroll.test'}, {'id': 'a'*64+'.io'}, {'id': site, 'name': 'a'*65},
				{'id': site, 'displayName': 'a'}, {'id': site, 'icon': 'a'*257}],
			3:[{}, {'id': b''}, {'id': bytes(65)}, {'id': 'user'}, {'id': first, 'displayName': True},
				{'id': first, 'name': 'a\x00b'}, {'id': first, 'name': 'あ'*22}, {'id': first, 'x': 'value'}],
			4:[[], ES256, [ES256, ES256], [dict(ES256,alg=-8)], [dict(ES256,type='other')], [dict(ES256,key=1)]],
			5:[None, {}, [descriptor(b'')], [descriptor(bytes(15))], [descriptor(second)]*2,
				[descriptor(bytes([i])*32) for i in range(5)], [dict(descriptor(second),type='otp')]],
			6:[{}, {'credProtect': 2}, {'credProtect': True}, {'credProtect': 4}, {'hmac-secret': True}],
			7:[{'rk': True}, {'up': False}, {'uv': False}, {'up': 1}, {'rk': 0}, {'uv': True}, {'x': True}],
			8:['x'*32, b'', bytes(16), bytes(33), None],
			9:[1, 3, '2', None],
			10:[1, 2],
			11:[True],
		}.items():
			for value in values:
				if value is None:
					body = {**fields,k: value}
					yield bytes([1,0xa0+len(body)])+b''.join(cbor.encode(i)+(b'\xf6' if v is None else cbor.encode(v))
						for i,v in sorted(body.items()))
				else:
					yield replace({k: value})
		yield b'\x02'+simple[1:]
		yield full+b'\x00'
		yield full+b'\xff'
		yield create(site, first, client, token, [bytes(1025-overhead)])
		yield b'\x01\xbf'+simple[2:]+b'\xff'
		yield b'\x01\xa7'+simple[2:]+b'\x09\x02'
		yield b'\x01\xa6\x02'+cbor.encode(fields[2])+b'\x01'+cbor.encode(client)+simple[3+len(cbor.encode(client))+1+len(cbor.encode(fields[2])):]
		yield simple.replace(cbor.encode(ES256), b'\xa2dtypejpublic-keycalg\x26')
		yield full.replace(cbor.encode(p[7]), b'\xa2bup\xf5brk\xf4')
		for bad in [b'\xc0\xaf', b'\xed\xa0\x80', b'\xf4\x90\x80\x80', b'\x80', b'\xf0\x9f']:
			yield replace({3:{'id': first, 'name':'a'*len(bad)}}).replace(b'dname'+bytes([0x60+len(bad)])+b'a'*len(bad),
				b'dname'+bytes([0x60+len(bad)])+bad)
		for old,new in ((b'\x01\xa9',b'\x01\xb8\x09'),(b'\x01X ',b'\x18\x01X '),(b'\x01X ',b'\x01Y\0 '),
				(b'\x01X ',b'\x01_X '),(b'\x01X ',b'\x01['+b'\xff'*8),(b'\x02\xa3bid',b'\x02\xa3x\x02id'),
				(b'calg\x26',b'calg\x38\x06'),(b'\x09\x02',b'\x09\x18\x02')):
			assert old in full
			yield new.join(full.rsplit(old,1)) if old==b'\x09\x02' else full.replace(old,new,1)
		yield b'\x01\xa6\x01'+b'\x81'*1000

	for data in invalid():
		yield b'\x00'+frame(data)
	for k in (1, 8):
		for i in range(32):
			changed = bytearray(fields[k])
			changed[i] ^= 1
			yield b'\x02'+frame(replace({k: bytes(changed)}))
	yield b'\xff'


if __name__ == '__main__':
	if sys.stdout.isatty():
		raise SystemExit('pipe the synthetic inputs into the test')
	for data in vectors():
		sys.stdout.buffer.write(data)

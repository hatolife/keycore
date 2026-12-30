"""0136。命令列を含まない一時データ。ROMの開始印・実在する版の行・OTP出力は使わない。"""
from hashlib import sha256
from struct import pack, pack_into, unpack_from
from cryptography.hazmat.primitives import hashes, serialization
from cryptography.hazmat.primitives.asymmetric import ec, utils


def digest(data):
	return sha256(data).digest()


def point(key):
	return key.public_key().public_bytes(serialization.Encoding.X962,
		serialization.PublicFormat.UncompressedPoint)[1:]


def sign(key, data):
	method = ec.ECDSA(utils.Prehashed(hashes.SHA256()))
	value = digest(data)
	sig = key.sign(value, method)
	key.public_key().verify(sig, value, method)
	return b''.join(x.to_bytes(32, 'big') for x in utils.decode_dss_signature(sig))


def generate(work, target, suffix, templates):
	board, role = target
	name = [b'keycore_pico2_minimal', b'keycore_pico2_integrated', b'sss44_auth_left', b'sss44_ram_left'][role-1]
	fg = role in (3, 4)
	table, count = (216, 8) if fg else (180, 12)
	metadata = templates[288:] if fg else templates[:288]
	marker = 0x5453434b
	if (len(templates) != 576 or len(suffix) != table+20 or unpack_from('<I', metadata)[0] != marker or
		unpack_from('<II', metadata, 16) != (0xf1000019, 0xf103) or unpack_from('<I', metadata, 96)[0] != table):
		raise ValueError('Unexpected test metadata')
	# 機種別の区画表と直前の無視ブロック以外は実ELFを使わない。疑似エントリ先は空。
	base, copy = 0x10000000, 8192
	body = bytearray(copy + 256) + suffix
	end = len(body)
	pack_into('<II', body, 0, 0x20082000, base+0x165)
	pack_into('<5I', body, 0x124, 0x7188ebf2, base+copy-count*4, base+copy, base+0x1b0, 0xe71aa390)
	pack_into('<7I', body, 0x138, marker, 0x10210142, 0x248, 0x80000, 0x3ff, copy+256-0x138, 0xab123579)
	pack_into('<3I', body, 0x1b0, base+copy, 0x20000110, 0x20000210)
	for i in range(count):
		pack_into('<I', body, copy-4*count+4*i, base+4096+12*i)
	for i, (kind, text) in enumerate([(0x02031c86, name), (0xb63cffbb, b'rp2350ss_fg16' if fg else b'pico2')]):
		pos = 5000 + 64*i
		pack_into('<III', body, 4096+12*i, 0x50520006, kind, base+pos)
		body[pos:pos+len(text)] = text
	pack_into('<i', body, end-8, 0x138-(end-table))
	unsigned = digest(body)
	pack_into('<I', body, end-8, table)
	issuer = ec.generate_private_key(ec.SECP256R1())
	keys = [ec.generate_private_key(ec.SECP256K1()) for _ in range(2)]

	def sample(rollback=25, old=False, change=None, outer=None, invalid=False, rows=None):
		# 異常な項目も変更後に署名し直す。本体の署名不一致だけを試す場合も目録は正しく署名する。
		key = keys[0 if old else 1]
		version, serial = (0x90010, 37) if old else (0x90011, 38)
		tail = bytearray(metadata)
		pack_into('<IH', tail, 12, version, rollback)
		if rows:
			pack_into('<HH', tail, 18, *rows)
		if change is not None:
			tail[change] ^= 1
		covered = pack('<I', 0x82000) + body + tail[:108]
		tail[112:176] = point(key)
		tail[176:240] = sign(key, covered)
		if invalid:
			tail[177] ^= 1
		tail[244:276] = digest(covered)
		image = body + tail
		statement = bytearray(b'KeyCore RP2350\x00\x02' + pack('<IBBHIIII', board, role, 1, rollback,
			version, len(image), 4, serial) + unsigned + digest(point(key)) + digest(image))
		if outer is not None:
			statement[outer] ^= 1
		if len(statement) != 136 or len(image) != end+288:
			raise ValueError('Invalid length')
		return statement + sign(issuer, statement) + image

	prefix = point(issuer) + b''.join(digest(point(key)) for key in keys)
	(work/'rollback.mock').write_bytes(prefix + sample(23, old=True) + sample())
	# 目録内の版・方式・機種・用途、VERSIONとロードマップ、HASH_DEF、末尾と本体署名の異常。
	tests = [sample(outer=i) for i in (15, 16, 20, 21, 22, 23, 24, 28, 32, 40, 72, 104)]
	tests += [sample(change=i) for i in (8, 9, 11, 12, 16, 18, 20, 22, 23, 52, 64, 76, 88, 104, 276, 280)]
	tests += [sample(invalid=True)]
	tests += [sample(rows=rows) for rows in ((0xf103, 0xf100), (0xf100, 0xf100))]
	tests += [sample(v) for v in (0, 1, 22, 23, 48, 49, 65535)]
	(work/'denied.mock').write_bytes(b''.join(tests))
	(work/'accepted.mock').write_bytes(b''.join(sample(v) for v in (24, 25, 47)))

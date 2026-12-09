"""現行のバイナリOpenPGPバックアップの外側パケット境界だけを検査する。"""

MAX_CIPHERTEXT = 3 * 1024 * 1024


def _scan_envelope(data, public, symmetric):
	# RFC4880互換の単一メッセージに限定する。暗号学的な完全性はGnuPGが検証する。
	if not isinstance(data, bytes) or not 0 < len(data) <= MAX_CIPHERTEXT:
		raise ValueError('invalid encrypted backup size')
	end = len(data)
	pos = 0
	counts = {1: 0, 3: 0}
	password = None
	public_packets = []
	def invalid():
		raise ValueError('invalid OpenPGP backup envelope')
	def take(n):
		nonlocal pos
		if n > end - pos:
			invalid()
		start = pos
		pos += n
		return start
	def number(n):
		start = take(n)
		return int.from_bytes(data[start:pos], 'big')
	def length():
		v = number(1)
		if v < 192:
			return v, False
		if v < 224:
			return ((v - 192) << 8) + number(1) + 192, False
		if v == 255:
			return number(4), False
		return 1 << (v & 31), True
	while pos < end:
		packet_start = pos
		header = number(1)
		if not header & 128:
			invalid()
		if header & 64:
			tag = header & 63
			size, partial = length()
		else:
			tag = (header >> 2) & 15
			kind = header & 3
			if kind == 3:
				invalid()
			size, partial = number(1 << kind), False
		if tag not in (1, 3, 18) or not size or (partial and (tag != 18 or size < 512)):
			invalid()
		start = take(size)
		if tag in counts:
			counts[tag] += 1
			if counts[tag] > (8 if tag == 1 else 1):
				invalid()
			if tag == 3:
				password = (packet_start, pos)
			else:
				public_packets.append((packet_start, start, pos))
			continue
		# 現行形式はSEIPD v1のみ。部分長は終端の確定長まで走査する。
		if data[start] != 1:
			invalid()
		chunks = 0
		while partial:
			chunks += 1
			if chunks > 8192:
				invalid()
			size, partial = length()
			take(size)
		if pos != end or bool(counts[1]) != public or bool(counts[3]) != symmetric:
			invalid()
		return password, packet_start, public_packets
	invalid()


def validate_envelope(data, public, symmetric):
	_scan_envelope(data, public, symmetric)


def public_key_envelope(data):
	# 混合メッセージ全体を検査し、対称鍵パケットだけを除いた復号用画像を得る。
	(start, end), _, _ = _scan_envelope(data, True, True)
	return data[:start] + data[end:]


def symmetric_key_envelope(data):
	# 混合メッセージ全体を検査し、対称鍵パケットと暗号化本文だけを選択する。
	(start, end), body, _ = _scan_envelope(data, True, True)
	return data[start:end] + data[body:]


def public_key_candidates(data):
	# 明示鍵パスフレーズ経路はv3 PKESKの非匿名受信者を一件ずつ選択する。
	_, body, packets = _scan_envelope(data, True, True)
	result = []
	for start, payload, end in packets:
		if end-payload <= 10 or data[payload] != 3 or not any(data[payload+1:payload+9]):
			raise ValueError('unsupported explicit recovery recipient')
		key_id = data[payload+1:payload+9].hex().upper()
		result.append((key_id, data[start:end]+data[body:]))
	return result

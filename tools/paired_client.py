#!/usr/bin/env python3
"""Paired評価用PCクライアント。製品では未有効化。秘密の恒久保存・自動再試行を行わない。"""
import hashlib
import hmac
import http.client
import re
import ssl
import struct
from time import monotonic_ns


class PairedError(RuntimeError):
	pass


def read_registered(trust, device, host, port, certificate, private_key, csrf, kind, record, consume, password=None):
	"""現用の独立署名と指紋を確認した自己署名個体のみを専用の信頼先にする。"""
	from manager_device_trust import DeviceTrust
	if type(trust) is not DeviceTrust or not callable(consume):
		raise PairedError('device trust required')
	lease = trust.borrow(device, host)
	return _request(host, port, None, lease.fingerprint, certificate, private_key, csrf, kind, record,
	                consume, password, lease.certificate, lambda: trust.check(lease),
	                lambda callback, body: trust.deliver(lease, callback, body))


def read_one(host, port, ca, fingerprint, certificate, private_key, csrf, kind, record, consume, password=None):
	"""専用CAと外部検証済みの固定指紋による従来の評価経路。"""
	return _request(host, port, ca, fingerprint, certificate, private_key, csrf, kind, record, consume, password, None, lambda: None, lambda callback, body: callback(body))


def _request(host, port, ca, fingerprint, certificate, private_key, csrf, kind, record, consume, password, leaf, check, deliver):
	"""個体信頼と明示解除済みの単一記録を要求し、同期コールバックの終了時に応答を消去する。"""
	if (not isinstance(host, str) or not re.fullmatch(r'[A-Za-z0-9.-]{1,253}', host) or type(port) is not int or not 1 <= port <= 65535
			or not isinstance(fingerprint, bytes) or len(fingerprint) != 32 or not any(fingerprint)
			or not isinstance(csrf, str) or not re.fullmatch(r'[0-9a-f]{32}', csrf) or csrf == '0' * 32
			or kind not in ('otp', 'password') or type(record) is not int or not 1 <= record <= 0xffffffffffffffff or not callable(consume)):
		raise PairedError('invalid paired request')
	# OSの一般CAやプロキシではなく、独立確認済みの専用CAと個体指紋を指定する。
	context = ssl.SSLContext(ssl.PROTOCOL_TLS_CLIENT)
	context.minimum_version = ssl.TLSVersion.TLSv1_2
	context.maximum_version = ssl.TLSVersion.TLSv1_2
	context.set_ciphers('ECDHE-ECDSA-AES128-GCM-SHA256')
	context.options |= ssl.OP_NO_TICKET
	if leaf is None:
		context.load_verify_locations(cafile=ca)
	else:
		context.load_verify_locations(cadata=leaf)
	context.load_cert_chain(certificate, private_key, password=password)
	connection = http.client.HTTPSConnection(host, port, context=context, timeout=5)
	# socketのtimeoutは各IO単位。低速受信で1要求の配送期限を延長させない。
	start = last = monotonic_ns()
	def live():
		nonlocal last
		now = monotonic_ns()
		if now < last or now - start >= 5_000_000_000:
			raise PairedError('paired delivery expired')
		last = now
	def checked_consume(data):
		# 登録経路は最終の失効照合後、同じロック内で再度検査する。
		live()
		consume(data)
	body = bytearray()
	try:
		check()
		live()
		connection.connect()
		peer = connection.sock.getpeercert(binary_form=True)
		if not peer or not hmac.compare_digest(hashlib.sha256(peer).digest(), fingerprint):
			raise PairedError('device identity mismatch')
		check()
		live()
		authority = host if port == 443 else f'{host}:{port}'
		connection.request('POST', '/api/v1/paired-' + kind, body=struct.pack('<QQ', 1, record), headers={
			'Host': authority, 'Origin': 'https://' + authority, 'X-KeyCore-CSRF': csrf,
			'Content-Type': 'application/octet-stream', 'Connection': 'close', 'Accept-Encoding': 'identity'})
		with connection.getresponse() as response:
			live()
			lengths = response.headers.get_all('Content-Length', [])
			if (response.status != 200 or len(lengths) != 1 or not re.fullmatch(r'[1-9][0-9]{0,2}', lengths[0])
					or response.headers.get_all('Content-Type') != ['application/octet-stream']
					or response.headers.get_all('Cache-Control') != ['no-store']
					or [v.lower() for v in response.headers.get_all('Connection', [])] != ['close']
					or any(response.headers.get_all(name) for name in ('Transfer-Encoding', 'Content-Encoding'))):
				raise PairedError('invalid or denied paired response')
			length = int(lengths[0])
			if length > 256:
				raise PairedError('paired response too large')
			body = bytearray(length)
			with memoryview(body) as view:
				at = 0
				while at < length:
					n = response.readinto(view[at:])
					if not n:
						raise PairedError('incomplete paired response')
					at += n
					live()
		if kind == 'otp' and (len(body) not in (6, 8) or not body.isdigit()):
			raise PairedError('invalid OTP response')
		# consumeは応答を保存せず同期処理する。Python/TLS内部の完全なRAM消去は保証しない。
		deliver(checked_consume, body)
	finally:
		body[:] = b'\0' * len(body)
		connection.close()

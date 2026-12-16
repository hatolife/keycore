"""PC側の評価用個体信頼。鍵・失効台帳・時計の取得元は独立して確認する。"""
from dataclasses import dataclass
from datetime import timezone
import hashlib
import hmac
import ipaddress
from threading import RLock

from cryptography import x509
from cryptography.exceptions import InvalidSignature
from cryptography.hazmat.primitives import hashes, serialization
from cryptography.hazmat.primitives.asymmetric import ec
from cryptography.x509.oid import ExtendedKeyUsageOID, NameOID

from manager_tls_registration import registration_message


class TrustError(ValueError):
	pass


def _verify(ok):
	if not ok:
		raise TrustError('device registration is not current')


def _time(cert, name):
	value = getattr(cert, name + '_utc', None)
	if value is None:
		value = getattr(cert, name).replace(tzinfo=timezone.utc)
	return int(value.timestamp())


@dataclass(frozen=True)
class _Record:
	revision: int
	fingerprint: bytes
	certificate: bytes
	first: int
	last: int


class DeviceTrust:
	"""1個体につき1つ。ネットワーク上の証明書や端末時計を自動採用しない。

	latest(device) は外部で失効確認済みの現用改訂のみを返す。未確認ならNone。
	utc() は信頼済みUTC秒。発行元の真正性や再起動後の単調性はこのクラスでは作れない。
	"""
	def __init__(self, device, address, authority_spki, authority_fingerprint, latest, utc):
		_verify(type(device) is int and 0 < device < 2**64 and type(address) is str)
		_verify(callable(latest) and callable(utc))
		_verify(type(authority_spki) is bytes and 0 < len(authority_spki) <= 256)
		_verify(type(authority_fingerprint) is bytes and len(authority_fingerprint) == 32)
		_verify(hmac.compare_digest(hashlib.sha256(authority_spki).digest(), authority_fingerprint))
		key = serialization.load_der_public_key(authority_spki)
		_verify(isinstance(key, ec.EllipticCurvePublicKey) and isinstance(key.curve, ec.SECP256R1))
		_verify(key.public_bytes(serialization.Encoding.DER, serialization.PublicFormat.SubjectPublicKeyInfo) == authority_spki)
		self._authority = key
		self._device, self._ip = device, ipaddress.IPv4Address(address)
		self._latest, self._utc = latest, utc
		self._lock, self._active, self._floor, self._observed, self._last_time = RLock(), None, 0, 0, 0

	def _check(self, record):
		rev, now = self._latest(self._device), self._utc()
		_verify(type(rev) is int and self._observed <= rev < 2**32 and rev > 0)
		self._observed = rev
		_verify(rev == record.revision and type(now) is int)
		_verify(record.first <= now < record.last and self._last_time <= now)
		self._last_time = now

	def register(self, certificate, revision, fingerprint, signature):
		"""別経路の指紋、固定局によるKCTR署名、公開証明書と現用改訂を全て照合。"""
		_verify(type(certificate) is bytes and type(signature) is bytes and 0 < len(signature) <= 72)
		message = registration_message(certificate, self._device, revision, fingerprint)
		try:
			self._authority.verify(signature, message, ec.ECDSA(hashes.SHA256()))
		except InvalidSignature:
			raise TrustError('invalid registration signature') from None
		cert = x509.load_der_x509_certificate(certificate)
		key = cert.public_key()
		_verify(isinstance(key, ec.EllipticCurvePublicKey) and isinstance(key.curve, ec.SECP256R1))
		_verify(self._authority.public_numbers() != key.public_numbers())
		_verify(cert.issuer == cert.subject and cert.subject == x509.Name([
			x509.NameAttribute(NameOID.COMMON_NAME, f'KeyCore-{self._device:016x}')]))
		_verify(isinstance(cert.signature_hash_algorithm, hashes.SHA256))
		try:
			key.verify(cert.signature, cert.tbs_certificate_bytes, ec.ECDSA(hashes.SHA256()))
			ext = lambda cls: cert.extensions.get_extension_for_class(cls).value
			_verify(not ext(x509.BasicConstraints).ca and ext(x509.KeyUsage).digital_signature)
			_verify(list(ext(x509.ExtendedKeyUsage)) == [ExtendedKeyUsageOID.SERVER_AUTH])
			_verify(list(ext(x509.SubjectAlternativeName)) == [x509.IPAddress(self._ip)])
		except (InvalidSignature, x509.ExtensionNotFound):
			raise TrustError('invalid device certificate') from None
		record = _Record(revision, message[20:], certificate, _time(cert, 'not_valid_before'), _time(cert, 'not_valid_after'))
		with self._lock:
			_verify(revision > self._floor)
			self._check(record)
			_verify(revision > self._floor)
			self._floor, self._active = revision, record

	def revoke(self):
		# 同じ署名の再登録や再割当で取得済みの借用を復活させない。
		with self._lock:
			self._active = None

	def check(self, record):
		with self._lock:
			_verify(record is not None and self._active is record)
			try:
				self._check(record)
			except Exception:
				if self._active is record:
					self._active = None
				raise
			_verify(self._active is record)

	def borrow(self, device, address):
		with self._lock:
			_verify(type(device) is int and device == self._device and type(address) is str and address == str(self._ip))
			record = self._active
			self.check(record)
			return record

	def deliver(self, record, consume, buffer):
		# 別スレッドによる失効と配送の順序を確定。ネットワーク待機中はロックしない。
		with self._lock:
			self.check(record)
			consume(buffer)

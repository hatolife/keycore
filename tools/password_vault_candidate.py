"""0036: local, generated-only KDBX4 experiment. No arbitrary vault import, clipboard or HID."""
import hashlib
import hmac
import io
import secrets

from pykeepass import PyKeePass, create_database
from manager_access import Action, ManagerAccess
from password_generator import generate_password


def _require(condition):
	if not condition:
		raise ValueError('invalid local vault candidate')


def _master(data):
	# The caller must hand over a fresh, owned buffer. Immutable Python/library copies are not erasable.
	_require(type(data) is bytearray and 16 <= len(data) <= 256 and 0 not in data)
	return data.decode('utf-8', errors='strict')


def _check(db):
	_require(db.version == (4, 0) and db.kdf_algorithm in ('argon2', 'argon2id') and db.encryption_algorithm == 'aes256')
	kdf = db.kdbx.header.value.dynamic_header.kdf_parameters.data.dict
	_require(kdf['M'].value == 64*1024*1024 and kdf['P'].value == 2 and kdf['I'].value == 14 and kdf['V'].value == 19)


def _record_id(value):
	_require(type(value) is int and 0 < value < 2**64)
	return f'KeyCore-{value:016x}'


class LocalVaultCandidate:
	"""Only the encrypted image and opaque record IDs outlive a call. Not a general KDBX reader."""
	def __init__(self, access, ids):
		_require(type(access) is ManagerAccess and type(ids) is tuple and 1 <= len(ids) <= 8)
		self._targets = tuple(_record_id(value) for value in ids)
		_require(len(set(self._targets)) == len(ids))
		self._access, self._digest = access, None
		self._new_id = secrets.token_hex(12)

	def create_target(self):
		return 'local-create:' + self._new_id + ':' + ','.join(self._targets)

	def item_target(self, ident):
		name = _record_id(ident)
		_require(self._digest is not None and name in self._targets)
		return 'local-use:' + self._digest.hex() + ':' + name

	def create(self, master):
		"""Create once; return only the KDBX bytes. No plaintext temporary file or shared default key."""
		def transform():
			db = create_database(io.BytesIO(), password=_master(master))
			_check(db)
			for name in self._targets:
				db.add_entry(db.root_group, name, '', generate_password())
			with io.BytesIO() as out:
				db.save(out)
				_require(0 < out.tell() <= 65536)
				return bytearray(out.getvalue())

		image = []
		def accept(data):
			_require(self._digest is None)
			image.append(bytes(data))
			self._digest = hashlib.sha256(data).digest()
		try:
			_require(self._digest is None)
			self._access.run_vault(Action.CREATE_PC_VAULT, self.create_target(), transform, accept)
			return image[0]
		finally:
			if type(master) is bytearray:
				master[:] = bytes(len(master))

	def use(self, image, ident, master, consume):
		"""Borrow one generated value for a synchronous local consumer; never return a list of passwords."""
		def transform():
			# Before paying a KDF cost accept only the image created by this instance, never input files.
			_require(type(image) is bytes and 0 < len(image) <= 65536)
			_require(hmac.compare_digest(self._digest, hashlib.sha256(image).digest()))
			db = PyKeePass(io.BytesIO(image), password=_master(master))
			_check(db)
			entry = db.find_entries(title=_record_id(ident), first=True)
			_require(entry is not None)
			return bytearray(entry.password, 'utf-8')
		try:
			target = self.item_target(ident)
			self._access.run_vault(Action.USE_PC_ITEM, target, transform, consume)
		finally:
			if type(master) is bytearray:
				master[:] = bytes(len(master))

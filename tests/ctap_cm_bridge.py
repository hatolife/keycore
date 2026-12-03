"""隔離CTAPエミュレーター専用のC++ CMバックエンド接続。製品・実アカウントでは使用しない。"""
import ctypes as C
from fido2.ctap import CtapError
from fido2.ctap2 import ClientPin, CredentialManagement
from credential_catalog import read_catalog


class Row(C.Structure):
	_fields_ = [('lengths', C.c_uint32 * 6), ('text', (C.c_uint8 * 256) * 4), ('credential', C.c_uint8 * 4096), ('user', C.c_uint8 * 64)]


Auth = C.CFUNCTYPE(C.c_int, C.POINTER(C.c_uint8), C.c_size_t)
Invalidate = C.CFUNCTYPE(None)
Info = C.CFUNCTYPE(C.c_int, C.POINTER(C.c_uint64), C.POINTER(C.c_uint32), C.POINTER(C.c_uint32))
Read = C.CFUNCTYPE(C.c_int, C.c_uint32, C.POINTER(Row))
Erase = C.CFUNCTYPE(C.c_int, C.c_uint64, C.c_uint32, C.POINTER(C.c_uint8), C.c_size_t)


class Ops(C.Structure):
	_fields_ = [('auth', Auth), ('invalidate', Invalidate), ('info', Info), ('read', Read), ('erase', Erase)]


def run_bridge(ctap, pin, library, target_rp):
	# 試験中は単一接続を排他的に所有し、外部CTAP変更がない。製品用の変更世代の代替ではない。
	manager, revision, deletes, rejected = None, 1, 0, 0
	errors = []

	def safe(fn):
		def call(*args):
			try:
				return fn(*args)
			except Exception as exc:
				errors.append(type(exc).__name__)
				return 0
		return call

	@Auth
	@safe
	def auth(data, size):
		nonlocal manager, rejected
		manager = None
		client = ClientPin(ctap)
		try:
			token = client.get_pin_token(C.string_at(data, size).decode('utf-8'), ClientPin.PERMISSION.CREDENTIAL_MGMT)
		except CtapError as exc:
			if exc.code == CtapError.ERR.PIN_INVALID:
				rejected += 1
				return 0
			raise
		manager = CredentialManagement(ctap, client.protocol, token)
		return 1

	@Invalidate
	def invalidate():
		nonlocal manager
		manager = None

	def catalog():
		if manager is None:
			raise RuntimeError('CM authorization required')
		data = read_catalog(manager)
		return data, sorted(data.credentials, key=lambda row: (row.rp_id, row.credential_id))

	@Info
	@safe
	def info(rev, count, remaining):
		data, _ = catalog()
		rev[0], count[0], remaining[0] = revision, data.existing, data.remaining
		return 1

	@Read
	@safe
	def read(index, out):
		_, rows = catalog()
		if index >= len(rows):
			return 0
		row = rows[index]
		parts = [v.encode('utf-8') for v in (row.rp_id, row.service, row.account, row.display_name)] + [row.credential_id, row.user_id]
		target = out.contents
		buffers = list(target.text) + [target.credential, target.user]
		for i, (value, buf) in enumerate(zip(parts, buffers)):
			if len(value) > len(buf):
				return 0
			target.lengths[i] = len(value)
			buf[:len(value)] = value
		return 1

	@Erase
	@safe
	def erase(expected, index, credential, size):
		nonlocal revision, deletes
		_, rows = catalog()
		if expected != revision or index >= len(rows) or rows[index].credential_id != C.string_at(credential, size) or rows[index].rp_id != target_rp:
			return 0
		manager.delete_cred({'type': 'public-key', 'id': rows[index].credential_id})
		revision += 1
		deletes += 1
		return 1

	lib = C.CDLL(str(library))
	lib.keycore_test_cm.argtypes = [C.POINTER(Ops), C.c_char_p, C.c_char_p]
	lib.keycore_test_cm.restype = C.c_int
	ops = Ops(auth, invalidate, info, read, erase)
	result = lib.keycore_test_cm(C.byref(ops), pin.encode('utf-8'), target_rp.encode('utf-8'))
	assert result == 0 and deletes == 1 and rejected == 1 and manager is None and not errors, (result, deletes, rejected, errors)

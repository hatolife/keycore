"""0031のKCVD/KCVS形式とのホスト相互運用モデル。実Flashの代替ではない。"""
from pathlib import Path
import struct
import sys
import unittest
sys.path.insert(0, str(Path(__file__).resolve().parents[1] / 'tools'))
try:
	from cryptography.exceptions import InvalidTag
	from cryptography.hazmat.primitives import hashes
	from cryptography.hazmat.primitives.ciphers.aead import AESGCM
	from cryptography.hazmat.primitives.kdf.hkdf import HKDFExpand
except ImportError:
	AESGCM = None
from credential_catalog import Catalog, Credential
from credential_inventory import decode, encode
from inventory_bindings import pack, unpack
from manager_access import ManagerAccess
from manager_bound_inventory import ManagerBoundInventory


# 0031のホスト試験用形式を独立に再現する。実製品の容量・ID割当ではない。
SIZE = 4096
SPECS = ((1, 3072), (4, 512))
VAULT = bytes([7])*16
DEK = bytes([0x11])*32


def snapshot(records):
	assert len(records) == len(SPECS)
	data = bytearray(b'KCVS\x01' + struct.pack('<I', len(SPECS)))
	for (ident, capacity), value in zip(SPECS, records):
		if len(value) > capacity:
			raise ValueError('snapshot capacity exceeded')
		data += struct.pack('<II', ident, len(value)) + value + bytes(capacity-len(value))
	return bytes(data) + bytes(SIZE-len(data))


def read_snapshot(data):
	if len(data) != SIZE or data[:9] != b'KCVS\x01' + struct.pack('<I', len(SPECS)):
		raise ValueError('invalid snapshot header')
	offset, records = 9, []
	for ident, capacity in SPECS:
		actual, length = struct.unpack_from('<II', data, offset)
		start = offset+8
		if actual != ident or length > capacity or any(data[start+length:start+capacity]):
			raise ValueError('invalid snapshot record')
		records.append(data[start:start+length])
		offset = start+capacity
	if any(data[offset:]):
		raise ValueError('invalid snapshot padding')
	return records


def header(record, generation, size):
	return b'KCVD\x01' + VAULT + struct.pack('<III', record, generation, size)


def aead(h, dek):
	return AESGCM(HKDFExpand(algorithm=hashes.SHA256(), length=32, info=b'KeyCore/Manager/v1/vault-data'+h).derive(dek))


def encrypt(data, generation, nonce):
	h = header(20, generation, len(data))
	return h+nonce+aead(h, DEK).encrypt(nonce, data, h)


def decrypt(data, generation, dek=DEK):
	h = header(20, generation, SIZE)
	if len(data) != 33+12+SIZE+16 or data[:33] != h:
		raise ValueError('invalid expected generation')
	return aead(h, dek).decrypt(data[33:45], data[45:], h)


@unittest.skipIf(AESGCM is None, 'requires cryptography for independent host AEAD reference')
class InventoryVaultTest(unittest.TestCase):
	def test_0031_known_vector(self):
		h = header(2, 3, 32)
		result = aead(h, DEK).encrypt(bytes(range(1,13)), bytes([0x22])*32, h)
		self.assertEqual(result.hex(), 'ce41accad9ee954d6667cb0264de7462233680492f56b181e85a5613ed1bad22d70af7ac9ed6e9ab116e29c15f412dcf')

	def test_inventory_encrypted_snapshot(self):
		access = ManagerAccess(lambda *_: True)
		access.connection_changed(True)
		access.unlock()
		initial = pack(encode(dict(version=1, items=[])), {})
		manager = ManagerBoundInventory(access, initial, SPECS[0][1])
		connection, identity, key = object(), b'd'*32, b'k'*32
		catalog = Catalog(1, 1, (Credential('example.invalid','Example','same','',b'user-handle',b'credential-id'),))
		def capture(service):
			handle = service.begin_capture(connection, identity, catalog)[0]['handle']
			return service.capture(connection, identity, handle, catalog, key, 'local-1', '2026-12-03T00:00:00Z', True)
		ident = capture(manager)
		local = manager.storage_candidate()
		cipher = encrypt(snapshot((local, b'unrelated-record')), 1, bytes(range(1,13)))
		for private in (b'example.invalid', b'credential-id', b'user-handle', next(iter(unpack(local)[1])).encode()):
			self.assertNotIn(private, cipher)
		for change in (0,33,45,len(cipher)-1):
			bad = bytearray(cipher)
			bad[change] ^= 1
			with self.assertRaises((InvalidTag,ValueError)):
				decrypt(bytes(bad), 1)
		with self.assertRaises(InvalidTag):
			decrypt(cipher, 1, b'z'*32)
		with self.assertRaises(ValueError):
			decrypt(cipher, 2)
		records = read_snapshot(decrypt(cipher, 1))
		self.assertEqual(records, [local, b'unrelated-record'])
		reopened = ManagerBoundInventory(access, records[0], SPECS[0][1])
		self.assertEqual(capture(reopened), ident)
		item = decode(reopened.snapshot())['items'][0]
		reopened.edit_metadata(item, 'new note', 'label')
		updated = encrypt(snapshot((reopened.storage_candidate(), records[1])), 2, bytes(range(13,25)))
		self.assertEqual(read_snapshot(decrypt(updated, 2))[1], records[1])
		with self.assertRaises(ValueError):
			decrypt(updated, 1)
		with self.assertRaises(ValueError):
			snapshot((b'x'*(SPECS[0][1]+1), records[1]))


if __name__ == '__main__':
	unittest.main()

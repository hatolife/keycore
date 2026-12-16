"""0032の実装でC++統合試験の台帳・照合用既知値を再生成する。"""
from hashlib import sha256
from hmac import new as hmac_new
from pathlib import Path
import re
import sys
import unittest
from unittest.mock import patch
from uuid import UUID

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / 'tools'))
from credential_catalog import Catalog, Credential
from credential_inventory import decode, encode
from inventory_bindings import binding_tag, pack, plan_bound_capture, plan_local_edit, unpack
from passkey_metadata import plan_metadata


class InventoryNativeVectorsTest(unittest.TestCase):
	def test_inventory_documents(self):
		# 本体専用形式と公開台帳を混同せず、実際の取込み・編集候補から生成する。
		credential = Credential('example.invalid', 'Example', 'same', 'Display', b'user', b'credential')
		catalog = Catalog(1, 1, (credential,))
		empty = pack(encode(dict(version=1, items=[])), {})
		with patch('inventory_capture.uuid4', return_value=UUID('11111111-1111-1111-1111-111111111111')):
			before, ident = plan_bound_capture(empty, empty, b'k'*32, b'd'*32, credential, catalog, 'local-1', '2026-12-03T00:00:00Z', True)
		inventory, bindings, check = unpack(before)
		item = decode(inventory)['items'][0]
		self.assertEqual(item['id'], ident)
		after = plan_local_edit(before, before, plan_metadata(inventory, item, 'note <tag>', 'work'))
		self.assertEqual(unpack(after)[1:], (bindings, check))
		cpp = (ROOT / 'tests/manager_inventory_fixture.hpp').read_text(encoding='utf-8')
		for name, expected in (('before', before), ('after', after)):
			actual = re.search(r'constexpr char '+name+r'Doc\[\]=R"json\((.*?)\)json";', cpp, re.DOTALL)
			self.assertIsNotNone(actual)
			self.assertEqual(actual.group(1).encode('utf-8'), expected)

	def test_binding_values(self):
		# 32BのHKDF ExpandはHMACの最初の1ブロックに相当する。試験専用の独立計算とする。
		derived = hmac_new(b'\x11'*32, b'KeyCore/Inventory/v1/binding-key'+b'\x07'*16+b'\x01', sha256).hexdigest()
		credential = Credential('example.invalid', 'Example', 'same', 'Display', b'user', b'credential')
		tag = binding_tag(b'k'*32, b'd'*32, credential)
		check = hmac_new(b'k'*32, b'KeyCore/Inventory/v1/key-check', sha256).hexdigest()
		cpp = (ROOT / 'tests/manager_inventory_binding.cpp').read_text(encoding='utf-8')
		for expected in (derived, tag, check):
			self.assertIn('"'+expected+'"', cpp)


if __name__ == '__main__':
	unittest.main()

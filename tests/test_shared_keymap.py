import json
from pathlib import Path
import struct
import sys
import unittest
import zlib
sys.path.insert(0, str(Path(__file__).resolve().parents[1] / 'tools'))
from shared_keymap import decode, export, plan_import, MAX_BYTES


def image(actions, board=42, keys=2, layers=2):
	data = struct.pack('<4sBBHI', b'KCKM', 1, layers, keys, board) + b''.join(bytes(a) for a in actions)
	return data + struct.pack('<I', zlib.crc32(data))


class SharedKeymapTest(unittest.TestCase):
	def setUp(self):
		self.source = image([(4,0,0,0), (5,0,0,0), (0,0,0,2), (6,0,0,0)])
		self.target = image([(7,0,0,0), (8,0,0,0), (9,0,0,0), (10,0,0,0)])
		self.mask = [True, False, True, True]
		self.data = export(self.source, self.mask)

	def test_deterministic_redaction(self):
		self.assertEqual(self.data, export(self.source, self.mask))
		self.assertEqual(decode(self.data)['actions'], [[[4,0,0,0], None], [[0,0,0,2], [6,0,0,0]]])
		changed_hidden = image([(4,0,0,0), (99,0,0,0), (0,0,0,2), (6,0,0,0)])
		self.assertEqual(self.data, export(changed_hidden, self.mask))

	def test_preserve_omitted_and_protected(self):
		plan = plan_import(self.data, self.target, [True,True,False,True])
		self.assertEqual(plan.before, self.target)
		self.assertEqual(plan.after, image([(4,0,0,0), (8,0,0,0), (9,0,0,0), (6,0,0,0)]))
		self.assertEqual(plan.changed, ((0,0),(1,1)))
		self.assertEqual(plan.omitted, ((0,1),))
		self.assertEqual(plan.protected, ((1,0),))

	def test_no_implicit_classification(self):
		for mask in (None, [], [True]*3, [1]*4, '1111'):
			with self.assertRaises(ValueError):
				export(self.source, mask)
			with self.assertRaises(ValueError):
				plan_import(self.data, self.target, mask)
		self.assertEqual(plan_import(self.data, self.target, [False]*4).after, self.target)
		self.assertEqual(plan_import(export(self.source, [False]*4), self.target, [True]*4).after, self.target)

	def test_incompatible_or_corrupt_image(self):
		for current in (image([(4,0,0,0)]*4, board=43), image([(4,0,0,0)]*4, keys=4, layers=1), self.target[:-1], self.target[:-1]+bytes([self.target[-1]^1])):
			with self.assertRaises(ValueError):
				plan_import(self.data, current, [True]*4)
		with self.assertRaises(ValueError):
			export(image([(255,0,0,0)]*4), [True]*4)

	def test_invalid_document(self):
		for key, value in (('version', True), ('version', 2), ('board', 0), ('keys', 65536), ('layers', 33), ('actions', []), ('comment', 'secret'), ('inventory', {})):
			doc = decode(self.data)
			doc[key] = value
			with self.assertRaises(ValueError):
				decode(json.dumps(doc).encode())
		for action in ([True,0,0,0], [4,0,0,3], [4,0,2,0], [4,0,0], 'otp', {'id':123}):
			doc = decode(self.data)
			doc['actions'][0][1] = action
			with self.assertRaises(ValueError):
				decode(json.dumps(doc).encode())
		for data in (self.data.replace(b'"version": 1', b'"version": 1, "version": 1'), b'['*10000, b' '* (MAX_BYTES+1), b'\xff'):
			with self.assertRaises(ValueError):
				decode(data)

	def test_maximum_geometry(self):
		maximum = image([(223,255,0,0)]*8192, keys=256, layers=32)
		data = export(maximum, [True]*8192)
		self.assertLessEqual(len(data), MAX_BYTES)
		self.assertEqual(plan_import(data, maximum, [True]*8192).after, maximum)


if __name__ == '__main__':
	unittest.main()

import copy
import json
import os
import subprocess
import tempfile
import struct
import sys
from pathlib import Path
import unittest
import zlib

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / 'tools'))
from import_vial_history import BOARD, convert_history, inspect_history


def example():
	data = {'version': 1, 'layout': [[['KC_A'] * 44] for _ in range(5)], 'tap_dance': [['KC_A', 'KC_NO', 'KC_B', 'KC_C', 175]]}
	data['layout'][1][0][0] = 'TD(0)'
	data['layout'][0][0][1] = 'TD(0)'
	return data


class HistoryImportTest(unittest.TestCase):
	def test_image(self):
		data = example()
		before = copy.deepcopy(data)
		image, report = convert_history(data, [(0, k) for k in reversed(range(44))])
		self.assertEqual(data, before)
		self.assertEqual(len(image), 1952)
		self.assertEqual(struct.unpack('<4sB3xII', image[:16]), (b'KCHI', 1, 896, 80))
		keymap, dance = image[16:912], image[912:992]
		self.assertEqual(keymap[12+42*4:12+43*4], bytes(4))
		self.assertEqual(struct.unpack('<4sBBHI', dance[:12]), (b'KCTD', 1, 5, 44, BOARD))
		for offset, key, layer in [(12, 42, 0), (44, 43, 1)]:
			self.assertEqual(struct.unpack('<HBBBBH', dance[offset:offset+8]), (key, layer, 0, 2, 1, 175))
			self.assertEqual(dance[offset+8:offset+32], bytes([4,0,0,0,5,0,0,0,0,0,0,0,4,0,0,0,6,0,0,0,0,0,0,0]))
		for part in (keymap, dance):
			self.assertEqual(struct.unpack('<I', part[-4:])[0], zlib.crc32(part[:-4]))
		self.assertEqual(image[992:], bytes(960))
		self.assertEqual(report['unconverted_tap_dance'], [])
		self.assertTrue(report['tap_dance_behavior_differences'])

	def test_rejections(self):
		for row in (['KC_A','KC_NO','KC_NO','KC_NO',175], ['KC_A','KC_TRNS','KC_B','KC_NO',175], ['KC_A','KC_NO','KC_B','KC_NO',0], ['KC_A','KC_NO','KC_B','KC_NO',True]):
			data = example()
			data['tap_dance'][0] = row
			with self.subTest(row=row), self.assertRaisesRegex(ValueError, 'TD\\(0\\)'):
				convert_history(data)
		data = example()
		data['tap_dance'] = []
		with self.assertRaisesRegex(ValueError, 'undefined'):
			convert_history(data)
		data = example()
		data['layout'][0][0] = ['TD(0)'] * 44
		with self.assertRaisesRegex(ValueError, 'capacity'):
			convert_history(data)

	def test_inspect_multiple_blockers(self):
		data = example()
		data['layout'][0][0][0] = 'TD(99)'
		data['layout'][0][0][2] = 'KC_UNKNOWN'
		data['layout'][0][0][3] = 'TD(1)'
		data['tap_dance'].append(['KC_A', 'KC_NO', 'KC_NO', 'KC_NO', 175])
		data['macro'] = [[1]]
		before = copy.deepcopy(data)
		order = [(0, k) for k in reversed(range(44))]
		report = inspect_history(data, order)
		self.assertFalse(report['convertible'])
		self.assertEqual(report['blocked_advanced'], ['macro'])
		self.assertEqual([(e['layer'], e['row'], e['col']) for e in report['unsupported_keys']], [(0, 0, 3), (0, 0, 2), (0, 0, 0)])
		self.assertIn('implicit repeated', report['unsupported_keys'][0]['reason'])
		self.assertIn('unsupported action', report['unsupported_keys'][1]['reason'])
		self.assertIn('undefined', report['unsupported_keys'][2]['reason'])
		self.assertEqual(len(report['tap_dance_references']), 2)
		self.assertEqual(data, before)
		with self.assertRaises(ValueError):
			convert_history(data, order, allow_advanced=True)
		script = Path(__file__).resolve().parents[1] / 'tools' / 'import_vial_history.py'
		with tempfile.TemporaryDirectory() as root:
			src, mapping, output = (Path(root) / name for name in ('layout.vil', 'order.json', 'layout.kchi'))
			src.write_text(json.dumps(data))
			mapping.write_text(json.dumps(order))
			cmd = [sys.executable, str(script), str(src), '--matrix-order', str(mapping)]
			result = subprocess.run(cmd + ['--inspect'], capture_output=True, text=True)
			self.assertEqual(result.returncode, 1)
			self.assertEqual(json.loads(result.stdout), json.loads(json.dumps(report)))
			result = subprocess.run(cmd + ['--output', str(output), '--allow-advanced', '--accept-dance-differences'], capture_output=True, text=True)
			self.assertEqual(result.returncode, 1)
			self.assertFalse(output.exists())
			self.assertEqual(json.loads(src.read_text()), before)

	def test_inspect_success_matches_conversion(self):
		data = example()
		self.assertEqual(inspect_history(data), convert_history(data)[1])

	def test_unreferenced_and_other_features(self):
		data = example()
		data['tap_dance'].append(['KC_D','KC_NO','KC_E','KC_NO',200])
		data['macro'] = [[1]]
		with self.assertRaises(ValueError):
			convert_history(data)
		_, report = convert_history(data, allow_advanced=True)
		self.assertEqual(report['unconverted_tap_dance'], [{'slot': 1, 'definition': data['tap_dance'][1]}])
		self.assertEqual(report['ignored_advanced'], ['macro'])

	def test_cli(self):
		script = Path(__file__).resolve().parents[1] / 'tools' / 'import_vial_history.py'
		with tempfile.TemporaryDirectory() as root:
			src, order, output = (Path(root) / name for name in ('layout.vil', 'order.json', 'layout.kchi'))
			src.write_text(json.dumps(example()))
			order.write_text(json.dumps([(0, k) for k in reversed(range(44))]))
			before = src.read_bytes(), order.read_bytes()
			cmd = [sys.executable, str(script), str(src), '--matrix-order', str(order)]
			def run(*args):
				return subprocess.run(cmd + list(args), capture_output=True, text=True)
			result = run('--inspect')
			self.assertEqual(result.returncode, 0, result.stderr)
			self.assertTrue(json.loads(result.stdout)['tap_dance_behavior_differences'])
			self.assertFalse(output.exists())
			self.assertEqual(run('--output', str(output)).returncode, 1)
			self.assertFalse(output.exists())
			for target in (src, order):
				self.assertEqual(run('--output', str(target), '--accept-dance-differences').returncode, 1)
			result = run('--output', str(output), '--accept-dance-differences')
			self.assertEqual(result.returncode, 0, result.stderr)
			expected, _ = convert_history(example(), [(0, k) for k in reversed(range(44))])
			self.assertEqual(output.read_bytes(), expected)
			self.assertEqual(run('--output', str(output), '--accept-dance-differences').returncode, 1)
			self.assertEqual(output.read_bytes(), expected)
			self.assertEqual((src.read_bytes(), order.read_bytes()), before)

	@unittest.skipUnless(os.environ.get('KEYCORE_VIAL_HISTORY_DECODER'), 'C++ decoder not configured')
	def test_cpp_codec(self):
		image, _ = convert_history(example(), [(0, k) for k in reversed(range(44))])
		with tempfile.TemporaryDirectory() as root:
			path = Path(root) / 'layout.kchi'
			path.write_bytes(image)
			subprocess.run([os.environ['KEYCORE_VIAL_HISTORY_DECODER'], str(path)], check=True)


if __name__ == '__main__':
	unittest.main()

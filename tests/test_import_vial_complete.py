import copy
import json
import os
from pathlib import Path
import shutil
import struct
import subprocess
import sys
import tempfile
import unittest
import zlib

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / 'tools'))
from import_vial_complete import convert_complete, macro_steps


def example():
	row = ['KC_NO'] * 44
	row[:7] = ['KC_A', 'KC_B', 'M0', 'OSM(MOD_LSFT)', 'OSL(2)', 'TD(0)', 'KC_D']
	return {'version': 1, 'layout': [[row[:]]] + [[['KC_TRNS'] * 44] for _ in range(4)],
		'settings': {'2': 50, '6': 1000, '18': 10}, 'macro': [[['down', 'KC_LCTRL'], ['tap', 'KC_C'], ['up', 'KC_LCTRL'], ['delay', 20]], []],
		'combo': [['KC_A', 'KC_B', 'KC_NO', 'KC_NO', 'KC_E']],
		'key_override': [{'trigger': 'KC_D', 'replacement': 'KC_F', 'layers': 65535, 'trigger_mods': 2, 'negative_mod_mask': 1, 'suppressed_mods': 2, 'options': 177}],
		'tap_dance': [['KC_A', 'KC_NO', 'KC_B', 'KC_C', 175]]}


def parts(image):
	nk, nd, ne = struct.unpack_from('<III', image, 8)
	return image[24:24+nk], image[24+nk:24+nk+nd], image[24+nk+nd:24+nk+nd+ne]


class CompleteImportTest(unittest.TestCase):
	def test_conversion(self):
		data = example()
		before = copy.deepcopy(data)
		image, report = convert_complete(data)
		self.assertEqual(data, before)
		self.assertEqual(len(image), 3072)
		self.assertEqual(image[:8], b'KCHI\x02\0\0\0')
		keys, dance, ext = parts(image)
		self.assertEqual((len(keys), len(dance), len(ext)), (896, 48, 104))
		self.assertEqual(ext[12:18], bytes([1, 6, 2, 1, 50, 2]))
		self.assertEqual(struct.unpack_from('<QIBB', ext, 20), (3, 31, 8, 0))
		self.assertEqual(struct.unpack_from('<BBBxH', ext, 36), (0, 0, 1, 0))
		self.assertEqual(struct.unpack_from('<BBBxH', ext, 48), (2, 0, 0, 10))
		self.assertEqual(struct.unpack_from('<BBBxI', ext, 72), (3, 2, 0, 1000))
		self.assertEqual(struct.unpack_from('<BBBxI', ext, 80), (4, 0, 2, 1000))
		self.assertEqual(struct.unpack_from('<6B2xI', ext, 88), (7, 2, 1, 2, 9, 0, 31))
		for part in (keys, dance, ext):
			self.assertEqual(struct.unpack('<I', part[-4:])[0], zlib.crc32(part[:-4]))
		self.assertEqual(image[24+896+48+104:], bytes(2000))
		self.assertEqual(report['converted_extensions'], {'combos': 1, 'macro_steps': 6, 'one_shot': 2, 'overrides': 1})
		self.assertTrue(report['extension_behavior_differences'])
		self.assertEqual(len(report['one_shot_behavior_differences']), 3)
		self.assertIn('does not support One Shot locks', report['one_shot_behavior_differences'][0])
		self.assertEqual(keys[12+2*4:12+5*4], bytes(12))
		# 物理順序変更をすべてのトリガーに適用する。
		_, _, reverse = parts(convert_complete(data, [(0, k) for k in reversed(range(44))])[0])
		self.assertEqual(reverse[17], 41)
		self.assertEqual(struct.unpack_from('<Q', reverse, 20)[0], (1<<43)|(1<<42))
		self.assertEqual(reverse[72], 39)
		self.assertEqual(reverse[80], 40)

	def test_explicit_debounce(self):
		data = {'version': 1, 'layout': [[['KC_NO']*44] for _ in range(5)], 'settings': {'debounce': 8}}
		image, report = convert_complete(data, debounce_ms=5)
		_, _, ext = parts(image)
		self.assertEqual((len(ext), ext[4], ext[7]), (24, 4, 5))
		self.assertEqual(report['configured_debounce_ms'], 5)
		self.assertEqual(report['unconverted_settings'], {'debounce': 8})
		self.assertIn('Unknown setting', report['unconverted_setting_reasons']['debounce'])
		from history_backup_image import validate_complete_image
		validate_complete_image(image)
		for invalid in (-1, 101, True, 1.5):
			with self.assertRaisesRegex(ValueError, 'explicit debounce'):
				convert_complete(data, debounce_ms=invalid)
		self.assertEqual(parts(convert_complete(data)[0])[2], b'')

	def test_tapping_term(self):
		data = {'version': 1, 'layout': [[['KC_NO']*44] for _ in range(5)], 'settings': {'7': 240, '8': 1}}
		image, report = convert_complete(data)
		_, _, ext = parts(image)
		self.assertEqual(len(ext), 24)
		self.assertEqual(ext[4], 3)
		self.assertEqual(struct.unpack_from('<H', ext, 18)[0], 240)
		self.assertEqual(report['converted_timing_settings'], {'7': 240})
		self.assertEqual(report['unconverted_settings'], {'8': 1})
		self.assertIn('policy bits', report['unconverted_setting_reasons']['8'])
		self.assertNotIn('7', report['unconverted_setting_reasons'])
		from history_backup_image import validate_complete_image
		validate_complete_image(image)
		for invalid in (-1, 10001, True, 1.5):
			data['settings']['7'] = invalid
			with self.assertRaisesRegex(ValueError, 'tapping term'):
				convert_complete(data)
		data['settings']['7'] = 0
		image, report = convert_complete(data)
		self.assertEqual(parts(image)[2], b'')
		self.assertEqual(report['unconverted_settings']['7'], 0)

	def test_combo_layers(self):
		data = example()
		# 最高層から透過する際に下位層の状態で位置が変わると、正しい物理マスクを選べない。
		data['layout'][1][0][0] = 'KC_NO'
		data['layout'][1][0][7] = 'KC_A'
		with self.assertRaisesRegex(ValueError, 'lower-layer'):
			convert_complete(data)
		for layer in data['layout'][2:]:
			layer[0][0] = 'KC_A'
			layer[0][7] = 'KC_NO'
		_, _, ext = parts(convert_complete(data)[0])
		self.assertEqual(ext[12], 2)
		self.assertEqual(struct.unpack_from('<QIBB', ext, 20), (3, 29, 8, 0))
		self.assertEqual(struct.unpack_from('<QIBB', ext, 36), (130, 2, 8, 0))

	def test_override_expansion(self):
		for options, required, suppress, masks in ((0xb9, 2, 2, [2]), (0xb9, 0x22, 0, [2, 32]), (0xb1, 0x26, 4, [6, 36])):
			data = example()
			data['key_override'][0].update(options=options, trigger_mods=required, suppressed_mods=suppress)
			image, report = convert_complete(data)
			_, _, ext = parts(image)
			self.assertEqual(report['converted_extensions']['overrides'], len(masks))
			self.assertEqual([struct.unpack_from('<6B2xI', ext, 88 + 12*i) for i in range(len(masks))], [(7, m, 1, suppress, 9, 0, 31) for m in masks])
		data = example()
		data['key_override'][0].update(options=0xb9, trigger_mods=0x22, suppressed_mods=0)
		data['key_override'] *= 17
		with self.assertRaisesRegex(ValueError, 'capacity exceeded.*slot 16'):
			convert_complete(data)

	def test_extra_keyboard_usages_and_aliases(self):
		data = example()
		data['layout'][0][0][0] = 'KC_P1'
		data['combo'][0][0] = 'KC_KP_1'
		data['layout'][0][0][7:15] = ['KC_F13', 'KC_F24', 'KC_NUBS', 'KC_INT2', 'KC_LANG2', 'KC_LCTRL', 'LT(2, KC_ESC)', 'LSFT(KC_PENT)']
		data['layout'][1][0][0] = 'KC_TRANSPARENT'
		keys, _, ext = parts(convert_complete(data)[0])
		self.assertEqual(keys[12:16], bytes([89, 0, 0, 0]))
		self.assertEqual(keys[40:72], bytes([104,0,0,0,115,0,0,0,100,0,0,0,136,0,0,0,145,0,0,0,0,1,0,0,41,0,2,1,88,2,0,0]))
		self.assertEqual(struct.unpack_from('<QIBB', ext, 20), (3, 31, 8, 0))
		data['layout'][0][0][15] = 'KC_KP_1'
		with self.assertRaisesRegex(ValueError, 'ambiguous combo'):
			convert_complete(data)

	def test_unconverted_settings_require_confirmation(self):
		with tempfile.TemporaryDirectory() as directory:
			root = Path(directory)
			src, out = root/'layout.vil', root/'layout.kchi'
			src.write_text(json.dumps({'version': 1, 'layout': [[['KC_NO']*44] for _ in range(5)], 'settings': {'unconverted': 123}}))
			cmd = [sys.executable, str(ROOT/'tools/import_vial_complete.py'), str(src), '--output', str(out)]
			self.assertEqual(subprocess.run(cmd, capture_output=True).returncode, 1)
			self.assertFalse(out.exists())
			self.assertEqual(subprocess.run(cmd + ['--accept-behavior-differences'], capture_output=True).returncode, 0)

	def test_macro_text(self):
		self.assertEqual(macro_steps([['text', 'aA1! ?']], 0), [
			(0,4,0,0),(1,4,0,0),(0,4,2,0),(1,4,2,0),(0,30,0,0),(1,30,0,0),
			(0,30,2,0),(1,30,2,0),(0,44,0,0),(1,44,0,0),(0,56,2,0),(1,56,2,0)])
		self.assertEqual(len(macro_steps([['text', 'a'*32]], 0)), 64)
		self.assertEqual(len(macro_steps([['text', 'a'*21]], 10)), 63)
		for rows, delay in [([['text','a'*33]],0),([['text','a'*22]],10),([['text','日本語']],0),([['text','\n']],0),([['text',123]],0),([['down','KC_LCTRL'],['text','a'],['up','KC_LCTRL']],0)]:
			with self.assertRaises(ValueError):
				macro_steps(rows, delay)
		data = example()
		data['macro'][0] = [['text', 'aA!']]
		_, _, ext = parts(convert_complete(data)[0])
		self.assertEqual(ext[13], 9)
		self.assertEqual(struct.unpack_from('<BBBxH', ext, 36+3*6), (0,4,2,0))

	def test_multiple_macros(self):
		data = example()
		data['layout'][0][0][7] = 'M1'
		data['macro'][1] = [['tap', 'KC_G']]
		_, _, ext = parts(convert_complete(data)[0])
		self.assertEqual(ext[4], 2)
		self.assertEqual(ext[17], 64)
		self.assertEqual(ext[39], 3)
		self.assertEqual(ext[39+6*6], 8)
		from history_backup_image import validate_kcix
		validate_kcix(ext)
		data['settings']['7'] = 240
		_, _, timed = parts(convert_complete(data)[0])
		self.assertEqual(timed[4], 3)
		self.assertEqual(timed[20:-4], ext[20:-4])
		validate_kcix(timed)
		bad = bytearray(ext); bad[39+6*6] = 3
		struct.pack_into('<I', bad, len(bad)-4, zlib.crc32(bad[:-4]))
		with self.assertRaises(ValueError):
			validate_kcix(bad)
		data['layout'][0][0][8] = 'M1'
		with self.assertRaisesRegex(ValueError, 'duplicate physical macro trigger'):
			convert_complete(data)

	def test_rejections(self):
		def reject(edit, message):
			data = example()
			edit(data)
			with self.assertRaisesRegex(ValueError, message):
				convert_complete(data)
		reject(lambda d: d['layout'][1][0].__setitem__(2, 'KC_X'), 'layer-dependent')
		reject(lambda d: d['layout'][0][0].__setitem__(7, 'KC_A'), 'ambiguous')
		reject(lambda d: d['layout'][0][0].__setitem__(20, 'OSM(MOD_LCTL)'), 'reserved')
		reject(lambda d: d['macro'][0].append(['text', 'secret-test-value日本語']), 'unsupported macro action')
		reject(lambda d: d['macro'][0].append(['down', 'KC_C']), 'balance')
		reject(lambda d: d['macro'][1].append(['tap', 'KC_C']), 'unconverted nonempty')
		reject(lambda d: d['combo'].append(['KC_A', 'KC_D', 'KC_NO', 'KC_NO', 'KC_G']), 'conflicting')
		reject(lambda d: d['settings'].__setitem__('2', 101), 'combo term')
		reject(lambda d: d['settings'].__setitem__('6', 0), 'one shot timeout')
		reject(lambda d: d['key_override'][0].__setitem__('options', 135), 'override options')
		reject(lambda d: d['key_override'][0].__setitem__('trigger_mods', 34), 'modifier or layer')
		reject(lambda d: d.__setitem__('alt_repeat_key', [{'keycode':'KC_A','alt_keycode':'KC_B'}]), 'unsupported active features')

	def test_cli(self):
		with tempfile.TemporaryDirectory() as directory:
			root = Path(directory)
			src, out = root/'layout.vil', root/'layout.kchi'
			src.write_text(json.dumps(example()))
			cmd = [sys.executable, str(ROOT/'tools/import_vial_complete.py'), str(src)]
			def run(*args):
				return subprocess.run(cmd + list(args), capture_output=True, text=True)
			self.assertEqual(run('--inspect').returncode, 0)
			self.assertEqual(run('--output', str(out)).returncode, 1)
			self.assertFalse(out.exists())
			self.assertEqual(run('--output', str(out), '--accept-behavior-differences').returncode, 0)
			self.assertEqual(out.read_bytes(), convert_complete(example())[0])
			self.assertEqual(run('--output', str(out), '--accept-behavior-differences').returncode, 1)
			data = example()
			data['macro'][0].append(['text','secret-test-value日本語'])
			src.write_text(json.dumps(data))
			result = run('--inspect')
			self.assertEqual(result.returncode, 1)
			self.assertNotIn('secret-test-value日本語', result.stdout + result.stderr)

	@unittest.skipUnless(shutil.which('node'), 'Node.js unavailable')
	def test_js_codec(self):
		_, _, ext = parts(convert_complete(example())[0])
		code = "const c=require('./configurator/kcix.js'),b=require('fs').readFileSync(0),g={board:0x53533434,keys:44,layers:5,reserved:(1n<<18n)|(1n<<20n)|(1n<<21n)}; process.stdout.write(c.encode(c.decode(b,g),g));"
		self.assertEqual(subprocess.check_output(['node', '-e', code], cwd=ROOT, input=ext), ext)

	@unittest.skipUnless(os.environ.get('KEYCORE_VIAL_COMPLETE_DECODER'), 'native decoder not configured')
	def test_cpp_codec(self):
		image, _ = convert_complete(example())
		with tempfile.TemporaryDirectory() as directory:
			path = Path(directory)/'layout.kchi'
			path.write_bytes(image)
			subprocess.run([os.environ['KEYCORE_VIAL_COMPLETE_DECODER'], str(path)], check=True)
			data = example()
			data['key_override'][0].update(options=0xb9, trigger_mods=0x22, suppressed_mods=0)
			data['settings']['7'] = 240
			path.write_bytes(convert_complete(data)[0])
			subprocess.run([os.environ['KEYCORE_VIAL_COMPLETE_DECODER'], str(path), 'expanded', '240'], check=True)
			path.write_bytes(convert_complete(data, debounce_ms=5)[0])
			subprocess.run([os.environ['KEYCORE_VIAL_COMPLETE_DECODER'], str(path), 'expanded', '240', '5'], check=True)


if __name__ == '__main__':
	unittest.main()

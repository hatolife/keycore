#!/usr/bin/env python3
"""外部ボードからのモジュール選択・処理段階の構成検査。"""
from pathlib import Path
import subprocess
import tempfile
import unittest

ROOT = Path(__file__).resolve().parents[1]


class ModuleSelection(unittest.TestCase):
	def configure(self, modules, extra='', error=None, build_test=False):
		with tempfile.TemporaryDirectory() as name:
			path = Path(name)
			(path / 'CMakeLists.txt').write_text(
				'cmake_minimum_required(VERSION 3.16)\nproject(ModuleSelection LANGUAGES CXX)\n'
				+ f'set(KEYCORE_MODULES "{modules}" CACHE STRING "")\n'
				+ f'add_subdirectory("{ROOT.as_posix()}/keycore" keycore)\n'
				+ extra + '\n', encoding='utf-8')
			result = subprocess.run(['cmake', '-S', name, '-B', str(path / 'build')],
				stdout=subprocess.PIPE, stderr=subprocess.STDOUT, text=True, check=False)
			if error is None:
				self.assertEqual(result.returncode, 0, result.stdout)
				if build_test:
					for command in (['cmake', '--build', str(path / 'build')], ['ctest', '--test-dir', str(path / 'build'), '--output-on-failure', '--no-tests=error']):
						result = subprocess.run(command, stdout=subprocess.PIPE, stderr=subprocess.STDOUT, text=True, check=False)
						self.assertEqual(result.returncode, 0, result.stdout)
			else:
				self.assertNotEqual(result.returncode, 0, result.stdout)
				self.assertIn(error, result.stdout)

	def test_selection(self):
		self.configure('tap_hold;keyboard_hid', '''
if(TARGET keycore::tap_dance)
	message(FATAL_ERROR "Unexpected Tap Dance")
endif()
keycore_validate_input_pipeline(tap_hold keyboard_hid)
''')
		self.configure('tap_hold;tap_dance;keyboard_hid', 'keycore_validate_input_pipeline(tap_dance tap_hold keyboard_hid)')
		self.configure('debounce;matrix;split;tap_hold;keyboard_hid', 'keycore_validate_input_pipeline(matrix split tap_hold keyboard_hid)')
		self.configure('', 'if(TARGET keycore::tap_hold)\nmessage(FATAL_ERROR "Unexpected Tap Hold")\nendif()')

	def test_nkro_selection(self):
		self.configure('keyboard_hid', 'if(TARGET keycore::nkro)\nmessage(FATAL_ERROR "Unexpected NKRO")\nendif()')
		self.configure('nkro', error='nkro requires keyboard_hid')
		self.configure('keyboard_hid;nkro', f'''
keycore_validate_input_pipeline(keyboard_hid)
add_executable(nkro_test "{ROOT.as_posix()}/tests/nkro.cpp")
target_link_libraries(nkro_test PRIVATE keycore::nkro)
enable_testing()
add_test(NAME nkro COMMAND nkro_test)
''', build_test=True)

	def test_extra_input_selection(self):
		self.configure('keyboard_hid', 'if(TARGET keycore::one_shot OR TARGET keycore::key_override OR TARGET keycore::macro OR TARGET keycore::combo)\nmessage(FATAL_ERROR "Unexpected extension")\nendif()')
		self.configure('one_shot', error='one_shot requires layer')
		self.configure('keyboard_hid;layer;one_shot;key_override;macro;combo', f'''
foreach(name one_shot key_override macro combo)
 add_executable(${{name}}_test "{ROOT.as_posix()}/tests/${{name}}.cpp")
 target_link_libraries(${{name}}_test PRIVATE keycore::${{name}} keycore::keyboard_hid)
 add_test(NAME ${{name}} COMMAND ${{name}}_test)
endforeach()
enable_testing()
''', build_test=True)

	def test_input_extensions_image(self):
		self.configure('layer;dynamic_keymap;configuration;one_shot;key_override;macro;combo', f'''
add_executable(input_extensions_image_test "{ROOT.as_posix()}/tests/input_extensions_image.cpp")
target_link_libraries(input_extensions_image_test PRIVATE keycore::configuration keycore::one_shot keycore::key_override keycore::macro keycore::combo)
enable_testing()
add_test(NAME input_extensions_image COMMAND input_extensions_image_test)
find_program(KEYCORE_TEST_NODE node)
if(KEYCORE_TEST_NODE)
 add_test(NAME input_extensions_image_js COMMAND "${{KEYCORE_TEST_NODE}}" "{ROOT.as_posix()}/tests/input_extensions_image.js" --native $<TARGET_FILE:input_extensions_image_test>)
endif()
''', build_test=True)

	def test_compact_history(self):
		self.configure('layer;tap_hold;tap_dance;dynamic_keymap;configuration;storage_journal;one_shot;key_override;macro;combo', f'''
add_executable(history_compact_snapshot_test "{ROOT.as_posix()}/tests/history_compact_snapshot.cpp")
target_link_libraries(history_compact_snapshot_test PRIVATE keycore::storage_journal keycore::tap_dance keycore::one_shot keycore::key_override keycore::macro keycore::combo)
enable_testing()
add_test(NAME history_compact_snapshot COMMAND history_compact_snapshot_test)
add_executable(vial_complete_decode_test "{ROOT.as_posix()}/tests/vial_complete_decode.cpp")
target_link_libraries(vial_complete_decode_test PRIVATE keycore::storage_journal keycore::tap_dance keycore::one_shot keycore::key_override keycore::macro keycore::combo)
find_package(Python3 REQUIRED COMPONENTS Interpreter)
add_test(NAME vial_complete_import COMMAND "${{CMAKE_COMMAND}}" -E env "KEYCORE_VIAL_COMPLETE_DECODER=$<TARGET_FILE:vial_complete_decode_test>" "${{Python3_EXECUTABLE}}" "{ROOT.as_posix()}/tests/test_import_vial_complete.py")
''', build_test=True)

	def test_oath_selection(self):
		for totp in (False, True):
			for hotp in (False, True):
				modules = ';'.join(name for name, enabled in (('oath_totp', totp), ('oath_hotp', hotp)) if enabled)
				extra = ''
				for name, enabled in (('oath_totp', totp), ('oath_hotp', hotp)):
					if enabled:
						extra += f'if(NOT TARGET keycore::{name})\nmessage(FATAL_ERROR "Missing {name}")\nendif()\n'
						extra += f'get_target_property(defs keycore_{name} INTERFACE_COMPILE_DEFINITIONS)\nif(NOT "KEYCORE_{name.upper()}=1" IN_LIST defs)\nmessage(FATAL_ERROR "Missing definition")\nendif()\n'
					else:
						extra += f'if(TARGET keycore::{name})\nmessage(FATAL_ERROR "Unexpected {name}")\nendif()\n'
				self.configure(modules, extra)

	def test_peripheral_selection(self):
		self.configure('', 'if(TARGET keycore::peripheral)\nmessage(FATAL_ERROR "Unexpected peripheral")\nendif()')
		self.configure('peripheral', f'''
enable_testing()
add_executable(peripheral_test "{ROOT.as_posix()}/tests/peripheral.cpp")
target_link_libraries(peripheral_test PRIVATE keycore::peripheral)
add_test(NAME peripheral COMMAND peripheral_test)
add_executable(peripheral_rp2040_test "{ROOT.as_posix()}/tests/peripheral_rp2040.cpp")
target_link_libraries(peripheral_rp2040_test PRIVATE keycore::peripheral)
target_include_directories(peripheral_rp2040_test PRIVATE "{ROOT.as_posix()}/keycore/platform/rp2040" "{ROOT.as_posix()}/tests/fake_peripheral")
add_test(NAME peripheral_rp2040 COMMAND peripheral_rp2040_test)
''', build_test=True)

	def test_invalid_selection(self):
		self.configure('tap_dance', error='tap_dance requires tap_hold')
		self.configure('tap_hold;tap_hold', error='Duplicate KeyCore module')
		self.configure('unknown', error='Unknown KeyCore module')
		self.configure('tap_hold;keyboard_hid', 'keycore_validate_input_pipeline(keyboard_hid tap_hold)', 'Invalid or conflicting input stage')
		self.configure('tap_hold', 'keycore_validate_input_pipeline(tap_hold tap_hold)', 'Duplicate or missing input module')
		self.configure('tap_hold', 'keycore_validate_input_pipeline(tap_dance)', 'Duplicate or missing input module')

	def test_external(self):
		self.configure('tap_hold;keyboard_hid', '''
keycore_add_input_module(custom "${CMAKE_CURRENT_SOURCE_DIR}" post_interpret tap_hold)
keycore_validate_input_pipeline(tap_hold custom keyboard_hid)
''')
		self.configure('tap_hold', 'keycore_add_input_module(custom "${CMAKE_CURRENT_SOURCE_DIR}" wrong)', 'Unknown input stage')
		self.configure('tap_hold', '''
keycore_add_input_module(custom "${CMAKE_CURRENT_SOURCE_DIR}" interpret)
keycore_validate_input_pipeline(tap_hold custom)
''', 'Invalid or conflicting input stage')
		self.configure('', 'keycore_add_input_module(custom "${CMAKE_CURRENT_SOURCE_DIR}" interpret custom)', 'custom requires custom')
		self.configure('', 'keycore_add_input_module(custom "${CMAKE_CURRENT_SOURCE_DIR}" interpret other)', 'custom requires other')


if __name__ == '__main__':
	unittest.main()

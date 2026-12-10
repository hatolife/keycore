import importlib.util
from pathlib import Path
import shutil
import subprocess
import tempfile
import unittest

from test_flash_reservation import MODULE

ROOT = Path(__file__).resolve().parents[1]
SPEC = importlib.util.spec_from_file_location('runtime_stack', ROOT/'scripts/reserve-runtime-stack.py')
STACK = importlib.util.module_from_spec(SPEC)
SPEC.loader.exec_module(STACK)
BASE = '''MEMORY {
    INCLUDE "pico_flash_region.ld"
    RAM(rwx) : ORIGIN =  0x20000000, LENGTH = 256k
    SCRATCH_X(rwx) : ORIGIN = 0x20040000, LENGTH = 4k
    SCRATCH_Y(rwx) : ORIGIN = 0x20041000, LENGTH = 4k
}
__flash_binary_start = ORIGIN(FLASH);
__flash_binary_end = ORIGIN(FLASH) + 256;
__StackLimit = ORIGIN(RAM) + LENGTH(RAM);
/* __StackOneBottom __StackOneTop __StackBottom __StackTop __HeapLimit __end__ __scratch_x_end__ __scratch_y_end__ */
'''


@unittest.skipUnless(shutil.which('cmake'), 'CMake required')
class Ss44HistoryComposition(unittest.TestCase):
    def test_selected_linker_uses_history48_boundary(self):
        with tempfile.TemporaryDirectory() as directory:
            fixture = Path(directory)
            for name, contents in {
                'pico-keys-sdk/src/led/led.c': 'keycore_ss44_config_notice keycore_ss44_presence_notice',
                'tinyusb/src/device/usbd.c': 'keycore_usb_stamp_event',
                'stub.cpp': '',
                'history48.ld': MODULE.reserve(BASE, history48=True),
                'runtime.ld': STACK.reserve(MODULE.reserve(BASE, history48=True)),
                'wrong-runtime.ld': STACK.reserve(MODULE.reserve(BASE)),
                'comment-only.ld': MODULE.reserve(BASE) + '\n/* 0x100f4000 */\n',
            }.items():
                file = fixture/name
                file.parent.mkdir(parents=True, exist_ok=True)
                file.write_text(contents)
            (fixture/'CMakeLists.txt').write_text(f'''cmake_minimum_required(VERSION 3.18)
project(ss44_history_composition LANGUAGES CXX)
set(KEYCORE_ROOT "{(ROOT/'keycore').as_posix()}")
set(PICO_BOARD waveshare_rp2040_zero)
set(PICO_TINYUSB_PATH "${{CMAKE_SOURCE_DIR}}/tinyusb")
foreach(lib matrix split keyboard_hid mod_tap layer_tap configuration tap_dance storage_journal combo macro one_shot key_override)
    add_library(keycore::${{lib}} INTERFACE IMPORTED)
endforeach()
function(pico_generate_pio_header)
endfunction()
function(pico_enable_stdio_uart)
endfunction()
function(pico_enable_stdio_usb)
endfunction()
add_executable(pico_fido stub.cpp)
include("{(ROOT/'keyboards/ss44/keycore-board.cmake').as_posix()}")
keycore_board_attach(pico_fido)
get_target_property(defs pico_fido COMPILE_DEFINITIONS)
file(WRITE "${{CMAKE_BINARY_DIR}}/composition.txt" "${{defs}}")
''')
            for label, compact, reserved, runtime, success in (
                ('normal', False, 'history48.ld', '', True),
                ('compact', True, 'history48.ld', 'runtime.ld', True),
                ('normal_wrong_runtime', False, 'history48.ld', 'wrong-runtime.ld', False),
                ('compact_wrong_runtime', True, 'history48.ld', 'wrong-runtime.ld', False),
                ('comment_only', False, 'comment-only.ld', '', False),
            ):
                with self.subTest(label=label):
                    build = fixture/label
                    result = subprocess.run(['cmake', '-S', directory, '-B', str(build),
                        '-DKEYCORE_SS44_MANAGER_NCM_PREVIEW=ON', '-DKEYCORE_SS44_HISTORY48_PREVIEW=ON',
                        '-DKEYCORE_SS44_APPROVAL_SAVE_PREVIEW=ON', '-DKEYCORE_SS44_TAP_DANCE_PREVIEW=ON',
                        '-DKEYCORE_SS44_CONFIG_APPROVAL_STYLE=operation', '-DKEYCORE_EXTERNAL_RAM_CONFIG=ON',
                        '-DKEYCORE_SPLIT_RAW_EVIDENCE=ON', '-DKEYCORE_SS44_FIDO_LOCAL_PRESENCE=ON',
                        f'-DKEYCORE_SS44_COMPACT_HISTORY_PREVIEW={int(compact)}',
                        f'-DKEYCORE_SS44_COMBO_MACRO_PREVIEW={int(compact)}',
                        f'-DKEYCORE_SS44_ONE_SHOT_OVERRIDE_PREVIEW={int(compact)}',
                        f'-DKEYCORE_RESERVED_LINKER={fixture/reserved}',
                        f'-DKEYCORE_RUNTIME_LINKER={fixture/runtime if runtime else ""}',
                    ], capture_output=True, text=True, timeout=20)
                    if success:
                        self.assertEqual(result.returncode, 0, result.stderr)
                        defines = (build/'composition.txt').read_text().split(';')
                        self.assertIn('KEYCORE_HISTORY_RESERVED_48K=1', defines)
                        self.assertEqual('SS44_COMPACT_HISTORY_PREVIEW=1' in defines, compact)
                    else:
                        self.assertNotEqual(result.returncode, 0, result.stdout)
                        self.assertIn('requires 48KiB reserved linker layout', result.stderr)
                        self.assertNotIn('SS44_COMPACT_HISTORY_PREVIEW=1',
                                         (build/'composition.txt').read_text() if (build/'composition.txt').exists() else '')


if __name__ == '__main__':
    unittest.main()

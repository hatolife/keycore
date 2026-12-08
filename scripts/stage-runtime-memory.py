#!/usr/bin/env python3
"""固定上流の評価用RAM計測フックをステージ済みソースに接続する。"""
import argparse
from pathlib import Path
import sys


def stage(root):
	# 既存の製品ソースは変更せず、評価用の複製にだけ接続する。
	changes = {
		'pico-keys-sdk/src/main.c': (
			('extern int rescue_migrate_keydev(void);', 'extern int rescue_migrate_keydev(void);\nextern void keycore_runtime_memory_begin(void);\nextern void keycore_runtime_memory_sample(void);'),
			('    serial_init();', '    keycore_runtime_memory_begin();\n    serial_init();'),
			('        button_task();', '        button_task();\n        keycore_runtime_memory_sample();'),
		),
		'pico-keys-sdk/src/usb/usb.c': (
			('void card_init_core1(void) {', 'extern void keycore_runtime_memory_begin(void);\nvoid card_init_core1(void) {\n    keycore_runtime_memory_begin();'),
		),
		'src/fido/cbor.c': (
			('void *cbor_thread(void *arg);', 'extern void keycore_runtime_memory_sample(void);\nvoid *cbor_thread(void *arg);'),
			('        flag = EV_EXEC_FINISHED;', '        keycore_runtime_memory_sample();\n        flag = EV_EXEC_FINISHED;'),
		),
		'pico-keys-sdk/src/apdu.c': (
			('void *apdu_thread(void *arg) {', 'extern void keycore_runtime_memory_sample(void);\nvoid *apdu_thread(void *arg) {'),
			('        finished_data_size = apdu_next();', '        finished_data_size = apdu_next();\n        keycore_runtime_memory_sample();'),
		),
	}
	outputs = {}
	for name, replacements in changes.items():
		path = root / name
		text = path.read_text(encoding='utf-8')
		if 'keycore_runtime_memory_' in text:
			raise ValueError('Runtime memory hooks already present: '+name)
		for old,new in replacements:
			if text.count(old)!=1:
				raise ValueError('Unexpected runtime memory hook: '+name)
			text = text.replace(old,new,1)
		outputs[path] = text
	cmake = root / 'CMakeLists.txt'
	text = cmake.read_text(encoding='utf-8')
	if 'runtime_memory_evaluation.c' in text or 'if(KEYCORE_RUNTIME_LINKER)' not in text:
		raise ValueError('Runtime memory evaluation requires staged runtime linker integration')
	outputs[cmake] = text+'''
# KeyCore runtime memory evaluation (not for distribution)
if(NOT KEYCORE_RUNTIME_LINKER)
    message(FATAL_ERROR "Runtime memory evaluation requires the extended stack linker")
endif()
target_sources(pico_fido PRIVATE "${KEYCORE_ROOT}/platform/rp2040/runtime_memory_evaluation.c")
# 0も有効な故障注入予算とする。既定値は物理境界で制限される。
set(KEYCORE_RUNTIME_HEAP_BUDGET_BYTES "270336" CACHE STRING "Evaluation heap budget in bytes")
string(LENGTH "${KEYCORE_RUNTIME_HEAP_BUDGET_BYTES}" _keycore_budget_length)
if(_keycore_budget_length GREATER 6 OR NOT KEYCORE_RUNTIME_HEAP_BUDGET_BYTES MATCHES "^(0|[1-9][0-9]*)$" OR KEYCORE_RUNTIME_HEAP_BUDGET_BYTES GREATER 270336)
    message(FATAL_ERROR "Invalid KEYCORE_RUNTIME_HEAP_BUDGET_BYTES")
endif()
target_compile_definitions(pico_fido PRIVATE KEYCORE_RUNTIME_HEAP_BUDGET_BYTES=${KEYCORE_RUNTIME_HEAP_BUDGET_BYTES})
target_compile_options(pico_fido PRIVATE -g)
target_link_options(pico_fido PRIVATE -Wl,--wrap=_sbrk)
'''
	for path, text in outputs.items():
		path.write_text(text,encoding='utf-8')


def main():
	p = argparse.ArgumentParser(description=__doc__)
	p.add_argument('stage',type=Path)
	a = p.parse_args()
	try:
		stage(a.stage)
	except (OSError,ValueError) as e:
		print(e,file=sys.stderr)
		return 1
	return 0


if __name__=='__main__':
	sys.exit(main())

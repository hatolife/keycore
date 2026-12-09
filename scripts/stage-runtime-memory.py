#!/usr/bin/env python3
"""固定上流の評価用RAM計測フックをステージ済みソースに接続する。"""
import argparse
from pathlib import Path
import sys


# 直接の確保失敗を検証済みの呼出しに限定する。SDK全体のpanicを無効にしない。
RECOVERABLE_CALLOC = {
	'src/fido/cbor_make_credential.c': ('    aut_data = (uint8_t *) calloc(1, aut_data_size);',),
	'src/fido/cbor_get_assertion.c': ('                uint8_t *new_datax = (uint8_t *)calloc(1, len);', '    aut_data = (uint8_t *) calloc(1, aut_data_size);'),
	'src/fido/credential.c': ('    copy_cred_id = (uint8_t *)calloc(1, cred_id_len);', '    cred->id.data = (uint8_t *) calloc(1, cred_id_len);'),
	'src/fido/cmd_authenticate.c': ('    uint8_t *tmp_kh = (uint8_t *) calloc(1, req->keyHandleLen);',),
	'src/fido/cbor_config.c': ('    uint8_t *verify_payload = (uint8_t *) calloc(1, 32 + 1 + 1 + raw_subpara_len);', '        uint8_t *dataf = (uint8_t *) calloc(1, 2 + minPinLengthRPIDs_len * RP_ID_HASH_LEN);'),
	'src/fido/cbor_client_pin.c': ('                minpin_update = (uint8_t *)calloc(1, size);',),
}


# 固定TinyCBORの文字列複製はNULLを既存のCborErrorOutOfMemoryとして返す。
TINYCBOR_DUP = 'pico-keys-sdk/third-party/tinycbor/src/cborparser_dup_string.c'
TINYCBOR_PATCHES = (
	('#include "memory.h"', '#include "memory.h"\n#if defined(CBOR_CUSTOM_ALLOC_INCLUDE)\n#error KeyCore runtime evaluation requires the default TinyCBOR allocator\n#endif\n#include <stddef.h>\nextern void* keycore_runtime_try_calloc(size_t count,size_t size);'),
	('    tmpbuf = cbor_malloc(*buflen);', '    tmpbuf = keycore_runtime_try_calloc(1, *buflen);'),
)


def patch_tinycbor_dup(text):
	if 'keycore_runtime_try_calloc' in text:
		raise ValueError('TinyCBOR allocation hook already present')
	for old,new in TINYCBOR_PATCHES:
		if text.count(old)!=1:
			raise ValueError('Unexpected TinyCBOR allocation site')
		text = text.replace(old,new,1)
	return text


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
	for name, allocations in RECOVERABLE_CALLOC.items():
		path = root / name
		text = outputs.get(path)
		if text is None:
			text = path.read_text(encoding='utf-8')
		include = '#include "picokeys.h"'
		if text.count(include) != 1 or 'keycore_runtime_try_calloc' in text:
			raise ValueError('Unexpected recoverable allocation declaration: '+name)
		text = text.replace(include, include+'\n#include <stddef.h>\nextern void* keycore_runtime_try_calloc(size_t count,size_t size);', 1)
		for old in allocations:
			if text.count(old) != 1:
				raise ValueError('Unexpected recoverable allocation site: '+name)
			text = text.replace(old, old.replace('calloc(', 'keycore_runtime_try_calloc('), 1)
		outputs[path] = text
	path = root / TINYCBOR_DUP
	outputs[path] = patch_tinycbor_dup(path.read_text(encoding='utf-8'))
	cmake = root / 'CMakeLists.txt'
	text = cmake.read_text(encoding='utf-8')
	if 'runtime_memory_evaluation.c' in text or 'if(KEYCORE_RUNTIME_LINKER)' not in text or 'runtime_newlib_lock.c' not in text or '-Wl,--wrap=__malloc_lock,--wrap=__malloc_unlock' not in text:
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
	p.add_argument('--tinycbor-only',action='store_true',help='Apply the same TinyCBOR hook to a local host-test copy only')
	a = p.parse_args()
	try:
		if a.tinycbor_only:
			path = a.stage / TINYCBOR_DUP
			path.write_text(patch_tinycbor_dup(path.read_text(encoding='utf-8')),encoding='utf-8')
		else:
			stage(a.stage)
	except (OSError,ValueError) as e:
		print(e,file=sys.stderr)
		return 1
	return 0


if __name__=='__main__':
	sys.exit(main())

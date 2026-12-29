#!/usr/bin/env python3
"""固定版picotoolで生成した4 MiB Pico 2の無署名評価版だけを検査する。"""
import argparse
import hashlib
import importlib
import json
from pathlib import Path
import re
import struct
import subprocess

import check_rp2350_ram

elf_size = importlib.import_module('elf-size')
BASE = elf_size.FLASH_BASE
BUDGET = elf_size.PICO2_FIRMWARE_END - BASE
E10_ADDRESS = BASE + 4*1024*1024 - 256
MAGIC = (0x0a324655, 0x9e5d5157)
END = struct.pack('<I', 0x0ab16f30)
ABSOLUTE = 0xe48bff57
ARM_S = 0xe48bff59


def verify_uf2(data):
	return verify_arm_uf2(data,E10_ADDRESS)


def verify_arm_uf2(data,e10_address):
	count = len(data)//512 - 1
	if len(data)%512 or not 1 <= count <= BUDGET//256:
		raise ValueError('Unexpected RP2350 UF2 size')
	# RP2350-E10。A2で末尾セクタを消去し得る特別なブロックは先頭の固定内容だけを許す。
	special = struct.pack('<8I', *MAGIC, 0xa000, e10_address, 256, 0, 2, ABSOLUTE)
	special += b'\xef'*256 + struct.pack('<I', 0x9957e304) + bytes(216) + END
	if data[:512] != special:
		raise ValueError('Invalid RP2350-E10 absolute block')
	for i in range(count):
		off = (i+1)*512
		header = struct.unpack_from('<8I', data, off)
		if header != (*MAGIC, 0x2000, BASE+i*256, 256, i, count, ARM_S) or data[off+288:off+512] != bytes(220)+END:
			raise ValueError(f'Unexpected rp2350-arm-s UF2 block {i}')
	return count*256


def verify_metadata(text,board,extra):
	expected = {'target chip':'RP2350', 'image type':'ARM Secure', 'pico_board':board,
		'sdk version':'2.1.1', 'binary start':hex(BASE), 'build attributes':'Release'}
	for key,value in {**extra,**expected}.items():
		found = re.findall(r'^ +'+re.escape(key)+r':[ \t]+(.+)$', text, re.MULTILINE)
		if not found or set(found) != {value}:
			raise ValueError('Unexpected picotool metadata: '+key)


def verify_info(text):
	verify_metadata(text,'pico2',{})
	partitions = re.findall(r'^ +partition (\d+) [^:]+:[ \t]+([^,\n]+)', text, re.MULTILINE)
	if partitions != [
		('0','00000000->00100000 S(rw) NSBOOT(rw) NS(rw)'),
		('1','00102000->003fe000 S(rw) NSBOOT(r) NS(-)'),
		('2','00100000->00102000 S(r) NSBOOT(w) NS(-)')]:
		raise ValueError('Unexpected Pico 2 partitions or permissions')


def verify_build(commands):
	files = [Path(row['file']).name for row in commands]
	for name in ('otp_disabled.c','rng_service.cpp','runtime_newlib_lock.c','sha256.c','ecdsa.c','ecp.c'):
		if files.count(name) != 1:
			raise ValueError('Expected one compilation of '+name)
	if set(files) & {'otp_rp2350.c','otp_rp2040.c','sha256_alt.c','hwrng.c'}:
		raise ValueError('Unexpected hardware backend')
	flags = {'-mcpu=cortex-m33','-DPICO_RP2350=1','-DKEYCORE_PICO2_EVALUATION=1',
		'-DKEYCORE_ENTROPY_EXPERIMENTAL_TRNG=1','-DPICO_RAND_ENTROPY_SRC_TRNG=0',
		'-DPICO_RAND_SEED_ENTROPY_SRC_TRNG=0','-DFORCE_BUTTON_WAIT=1','-DDEBUG_APDU=0'}
	for row,name in zip(commands,files):
		if name in ('sha256.c','ecdsa.c','ecp.c') and not {'-ffunction-sections','-fdata-sections'}.issubset(row['command'].split()):
			raise ValueError('Expected per-function Mbed TLS linkage: '+name)
		if name in ('rng_service.cpp','otp_disabled.c','rand.c','random.c') and not flags.issubset(row['command'].split()):
			raise ValueError('Missing evaluation options: '+name)


def verify_symbols(lines, mode):
	names = {parts[-1] for line in lines if len(parts := line.split()) == 3 and parts[1] not in ('U','u')}
	keyboard = {'keycore_keyboard_task','keycore_presence_begin','keycore_presence_poll','keycore_presence_end'}
	required = {'keycore_rng_initialize','keycore_rng_available','keycore_rng_reseed','keycore_rng_fill',
		'mbedtls_ctr_drbg_seed','mbedtls_ctr_drbg_reseed','mbedtls_ctr_drbg_random','force_button_wait',
		'otp_platform_init','__wrap___malloc_lock','__wrap___malloc_unlock','keycore_runtime_try_calloc'}
	if mode == 'integrated':
		required.update(keyboard)
	elif mode != 'minimal' or keyboard & names:
		raise ValueError('Unexpected Pico 2 mode')
	prohibited = ('otp_write','otp_enable_secure_boot','otp_platform_enable_secure_boot',
		'cmd_secure','rom_func_otp_access','rom_otp_access','hwrng_','get_rand_','trng_sample_')
	if required-names or any(name.startswith(prohibited) for name in names):
		raise ValueError(f'Unexpected Pico 2 linkage, missing {sorted(required-names)}')


def verify_calls(elf):
	calls = {'_malloc_r':('__wrap___malloc_lock','__wrap___malloc_unlock'),
		'random_init':('keycore_rng_initialize',), 'random_fill_iterator':('keycore_rng_fill',)}
	for function in ('cbor_make_credential','cbor_get_assertion','credential_load','cmd_authenticate',
			'cbor_config','cbor_client_pin','_cbor_value_dup_string'):
		calls[function] = ('keycore_runtime_try_calloc',)
	for function,targets in calls.items():
		assembly = subprocess.check_output(['arm-none-eabi-objdump','-d','--disassemble='+function,elf], text=True)
		if any('<'+name+'>' not in assembly for name in targets):
			raise ValueError('Missing evaluation call in '+function)


def verify(run, mode):
	build = run/'output'
	elf_path,uf2_path = build/'pico_fido.elf',build/'pico_fido.uf2'
	elf,uf2 = elf_path.read_bytes(),uf2_path.read_bytes()
	used = verify_uf2(uf2)
	elf_size.verify_load_image(uf2[512:], elf, BASE, BUDGET)
	report = elf_size.measure(elf, pico2=True)
	elf_size.require_runtime_stacks(report, pico2=True)
	lines = (run/'firmware.nm').read_text().splitlines()
	sizes = check_rp2350_ram.check(lines, (32768,8192,16384))
	if sizes['heap'] != report['linker_ram']['heap_address_span_bytes']:
		raise ValueError('ELF and nm heap boundaries disagree')
	verify_symbols(lines, mode)
	verify_build(json.loads((build/'compile_commands.json').read_text()))
	verify_calls(elf_path)
	verify_info(subprocess.check_output(['picotool','info','-a',uf2_path], text=True))
	frames = json.loads((run/'stack-usage.json').read_text())
	if frames['unbounded_dynamic_frames'] or not frames['frames'] or max(f['bytes'] for f in frames['frames']) >= 8192:
		raise ValueError('Review unbounded or oversized stack frames')
	return {'board':'pico2','mode':mode,'evaluation_only':True,'secure_boot':False,
		'firmware_page_bytes':used,'firmware_limit_bytes':BUDGET,'e10_absolute_page':hex(E10_ADDRESS),
		'uf2_sha256':hashlib.sha256(uf2).hexdigest(), 'elf_sha256':hashlib.sha256(elf).hexdigest(),
		'largest_reported_frame_bytes':max(f['bytes'] for f in frames['frames']), 'elf':report}


if __name__ == '__main__':
	parser = argparse.ArgumentParser(description=__doc__)
	parser.add_argument('run', type=Path)
	parser.add_argument('mode', choices=('minimal','integrated'))
	args = parser.parse_args()
	try:
		result = verify(args.run, args.mode)
		(args.run/'report.json').write_text(json.dumps(result,indent=2)+'\n')
		print(f"PASS: Pico 2 {args.mode}, {result['firmware_page_bytes']} bytes, SHA256 {result['uf2_sha256']}")
	except (OSError, ValueError, KeyError, subprocess.CalledProcessError) as error:
		parser.error(str(error))

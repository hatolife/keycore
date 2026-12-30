#!/usr/bin/env python3
"""固定版picotoolで生成したPico 2とSSS44左の無署名認証評価版だけを検査する。"""
import argparse
import hashlib
import importlib
import json
from pathlib import Path
import re
import struct
import subprocess

import check_rp2350_ram
import rp2350_stack

elf_size = importlib.import_module('elf-size')
BASE = elf_size.FLASH_BASE
BUDGET = elf_size.PICO2_FIRMWARE_END - BASE
E10_ADDRESS = BASE + 4*1024*1024 - 256
FG16 = "rp2350ss_fg16"
FG16_E10 = BASE + 16*1024*1024 - 256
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


# 0126。鍵盤は8 B入力、FIDOは64 B入出力、設定は独立した16 B Featureだけに固定する。
FG16_USB = {
	'desc_hid_report_kb':('R','05010906a101050719e029e715002501950875018102950175088101050819012905950575019102950175039101050719002aff00150026ff00950675088100c0'),
	'desc_hid_report':('R','06d0f10901a1010920150026ff007508954081020921150026ff00750895409102c0'),
	'desc_hid_report_config':('R','0644ff0901a101150026ff00750895100901b102c0'),
	'tud_vendor_control_xfer_cb':('W','00207047')
}


def verify_xip_symbols(lines,pages,expected):
	for name,(kind,data) in expected.items():
		entry, = [line.split() for line in lines if line.endswith(' '+name)]
		addr,size,typ,_ = entry
		start = int(addr,16)-BASE
		if typ!=kind or start<0 or int(size,16)*2!=len(data) or pages[start:start+int(size,16)].hex()!=data:
			raise ValueError('Unexpected USB: '+name)


# verify_load_imageでELFの全ロード内容を照合した後、RAM初期値を仮想アドレスから確認する。
def verify_usb_defaults(lines,elf,mode):
	phoff, = struct.unpack_from('<I',elf,28)
	span,count = struct.unpack_from('<HH',elf,42)
	def value(name,length):
		entry, = [line.split() for line in lines if line.endswith(' '+name)]
		address,size,kind,_ = entry
		if kind!='T' or int(size,16)!=length:
			raise ValueError('Unexpected USB data: '+name)
		offsets = []
		for i in range(count):
			typ,off,vaddr,_,n,_,_,_ = struct.unpack_from('<8I',elf,phoff+i*span)
			delta = int(address,16)-vaddr
			if typ==1 and delta>=0 and delta+length<=n:
				offsets.append(off+delta)
		start, = offsets
		return elf[start:start+length]
	if value('desc_device',18)!=bytes.fromhex('12010002000000408a2efe10000901020301'):
		raise ValueError('Unexpected USB device descriptor')
	length = 91 if mode=='integrated' else 66
	# インターフェースと合計長は列挙時のusb_desc_setupで設定する。初期属性はバス給電・100 mA。
	if value('desc_config',length)!=bytes.fromhex('090200000001048032')+bytes(length-9):
		raise ValueError('Unexpected USB configuration defaults')


def verify_metadata(text,board,extra):
	expected = {'target chip':'RP2350', 'image type':'ARM Secure', 'pico_board':board,
		'sdk version':'2.1.1', 'binary start':hex(BASE), 'build attributes':'Release'}
	for key,value in {**extra,**expected}.items():
		found = re.findall(r'^ +'+re.escape(key)+r':[ \t]+(.+)$', text, re.MULTILINE)
		if not found or set(found) != {value}:
			raise ValueError('Unexpected picotool metadata: '+key)


def verify_info(text,board='pico2',*,ram=False,mode=None):
	if ram and board!=FG16:
		raise ValueError('RAM editing requires FG16')
	extra = {}
	if board==FG16:
		extra = {'name':'sss44_ram_left' if ram else 'sss44_auth_left', 'boot2_name':'boot2_w25q080',
			'description':'KeyCore FG16 16MiB RAM editing evaluation only' if ram else 'KeyCore FG16 16MiB authentication evaluation only',
			'un-partitioned space':'S(-) NSBOOT(w) NS(-), uf2 { absolute }'}
	elif board!='pico2':
		raise ValueError('Unexpected evaluation board')
	if mode is not None:
		if mode not in ('minimal','integrated') or (board==FG16 and mode!='integrated'):
			raise ValueError('Unexpected mode')
		if board=='pico2':
			extra['name']='keycore_pico2_'+mode
	verify_metadata(text,board,extra)
	partitions = re.findall(r'^ +partition (\d+) [^:]+:[ \t]+([^,\n]+)', text, re.MULTILINE)
	expected = [
		('0','00000000->00100000 S(rw) NSBOOT(rw) NS(rw)'),
		('1','00102000->003fe000 S(rw) NSBOOT(r) NS(-)'),
		('2','00100000->00102000 S(r) NSBOOT(w) NS(-)')]
	if board==FG16:
		expected.append(('3','003fe000->00ffe000 S(-) NSBOOT(-) NS(-)'))
	if partitions != expected:
		raise ValueError('Unexpected RP2350 partitions or permissions')


def verify_build(commands,board='pico2',*,ram=False):
	if ram and board!=FG16:
		raise ValueError('RAM editing requires FG16')
	files = [Path(row['file']).name for row in commands]
	for name in ('otp_disabled.c','rng_service.cpp','runtime_newlib_lock.c','sha256.c','ecdsa.c','ecp.c'):
		if files.count(name) != 1:
			raise ValueError('Expected one compilation of '+name)
	if set(files) & {'otp_rp2350.c','otp_rp2040.c','sha256_alt.c','hwrng.c'}:
		raise ValueError('Unexpected hardware backend')
	flags = {'-mcpu=cortex-m33','-DPICO_RP2350=1','-DKEYCORE_FG16_EVALUATION=1' if board==FG16 else '-DKEYCORE_PICO2_EVALUATION=1',
		'-DKEYCORE_ENTROPY_EXPERIMENTAL_TRNG=1','-DPICO_RAND_ENTROPY_SRC_TRNG=0',
		'-DPICO_RAND_SEED_ENTROPY_SRC_TRNG=0','-DFORCE_BUTTON_WAIT=1','-DDEBUG_APDU=0'}
	if board==FG16:
		for name in ('auth_keyboard.cpp','physical_presence_bridge.cpp','usb_generation.cpp','pio.c','hid.c'):
			if files.count(name)!=1:
				raise ValueError('Missing FG16 input source: '+name)
		if set(files) & {'keyboard.cpp','led_pico.c','led_cyw43.c','led_ws2812.c','led_pimoroni.c'}:
			raise ValueError('Unexpected FG16 peripheral')
	for row,name in zip(commands,files):
		options = [f for f in row['command'].split() if f.startswith(('-DKEYCORE_FG16_RAM_EVALUATION','-UKEYCORE_FG16_RAM_EVALUATION'))]
		if options or (ram and name in ('auth_keyboard.cpp','physical_presence_bridge.cpp','hid.c')):
			if not ram or options!=['-DKEYCORE_FG16_RAM_EVALUATION=1']:
				raise ValueError('Unexpected FG16 RAM editing options: '+name)
		if board==FG16 and any(flag in row['command'] for flag in (
				'-DKEYCORE_PICO2_EVALUATION','-DKEYCORE_PICO_FIDO_LOCAL_PRESENCE','-DSS44_FIDO_LOCAL_PRESENCE',
				'-DKEYCORE_USB_SAVE','-DKEYCORE_MANAGER_NCM','-DPICO_DEFAULT_LED_PIN','-DPICO_DEFAULT_UART')):
			raise ValueError('Incompatible FG16 option: '+name)
		if board=='pico2' and '-DKEYCORE_FG16_EVALUATION' in row['command']:
			raise ValueError('Unexpected FG16 option: '+name)
		if name in ('sha256.c','ecdsa.c','ecp.c') and not {'-ffunction-sections','-fdata-sections'}.issubset(row['command'].split()):
			raise ValueError('Expected per-function Mbed TLS linkage: '+name)
		if name in ('rng_service.cpp','otp_disabled.c','rand.c','random.c','auth_keyboard.cpp','physical_presence_bridge.cpp') and not flags.issubset(row['command'].split()):
			raise ValueError('Missing evaluation options: '+name)


def verify_symbols(lines, mode, board='pico2',*,ram=False):
	if ram and board!=FG16:
		raise ValueError('RAM editing requires FG16')
	names = {parts[-1] for line in lines if len(parts := line.split()) == 3 and parts[1] not in ('U','u')}
	keyboard = {'keycore_keyboard_task','keycore_presence_begin','keycore_presence_poll','keycore_presence_end_at' if board==FG16 else 'keycore_presence_end'}
	required = {'keycore_rng_initialize','keycore_rng_available','keycore_rng_reseed','keycore_rng_fill',
		'mbedtls_ctr_drbg_seed','mbedtls_ctr_drbg_reseed','mbedtls_ctr_drbg_random','force_button_wait',
		'otp_platform_init','__wrap___malloc_lock','__wrap___malloc_unlock','keycore_runtime_try_calloc'}
	if mode == 'integrated':
		required.update(keyboard)
	elif mode != 'minimal' or keyboard & names:
		raise ValueError('Unexpected Pico 2 mode')
	prohibited = ('tud_remote_wakeup','otp_write','otp_enable_secure_boot','otp_platform_enable_secure_boot',
		'cmd_secure','rom_func_otp_access','rom_otp_access','hwrng_','get_rand_','trng_sample_')
	if board==FG16:
		if mode!='integrated':
			raise ValueError('FG16 requires physical approval and split keyboard')
		required.update({'keycore_fg16_setup','keycore_keyboard_get','keycore_config_set','keycore_config_get',
			'keycore_usb_generation','pio_sm_init','tud_hid_n_keyboard_report','tud_disconnect',
			'tud_hid_set_idle_cb','tud_hid_report_failed_cb','cbor_make_credential','cbor_get_assertion',
			'cbor_client_pin','cmd_authenticate','rescue_migrate_keydev','led_driver_dummy'})
		prohibited += ('board_init','button_task','picok_board_button_read','picok_get_bootsel_button','get_bootsel_button',
			'cmd_reboot','usb_secure_reboot_now','rescue_select','man_select','cmd_write_config','cmd_factory_reset',
			'phy_save','phy_load','led_driver_init_pico','led_driver_init_pimoroni','led_driver_init_ws2812',
			'keycore_presence_end.','uart_','stdio_uart_','i2c_','tud_cdc_','tud_msc_','keycore_save_')
		if 'keycore_presence_end' in names:
			raise ValueError('Unexpected physical approval callback')
	editing = {'keycore_fg16_ctap_idle','keycore_fg16_ctap_received','keycore_fg16_complete'}
	if board==FG16:
		for part in ('5sss4411RamKeyboard','5sss4410RamMapping','7keycore12DanceFeature','7keycore8TapDance'):
			if ram!=any(part in name for name in names):
				raise ValueError('Unexpected FG16 module linkage: '+part)
	if ram:
		required.update(editing)
	elif editing & names:
		raise ValueError('Unexpected FG16 RAM callbacks')
	bad = {name for name in names if name.startswith(prohibited)}
	if required-names or bad:
		raise ValueError(f'Unexpected RP2350 linkage, missing {sorted(required-names)}, prohibited {sorted(bad)}')


def verify_calls(elf,board='pico2',*,ram=False):
	if ram and board!=FG16:
		raise ValueError('RAM editing requires FG16')
	calls = {'_malloc_r':('__wrap___malloc_lock','__wrap___malloc_unlock'),
		'random_init':('keycore_rng_initialize',), 'random_fill_iterator':('keycore_rng_fill',)}
	for function in ('cbor_make_credential','cbor_get_assertion','credential_load','cmd_authenticate',
			'cbor_config','cbor_client_pin','_cbor_value_dup_string'):
		calls[function] = ('keycore_runtime_try_calloc',)
	if board==FG16:
		calls.update({'main':('keycore_fg16_setup','low_flash_init','usb_init','flash_task'),
			'button_wait':('keycore_presence_begin','execute_tasks','keycore_presence_poll','keycore_presence_end_at'),
			'execute_tasks':('tud_task_ext','keycore_keyboard_task','usb_task'),
			'keycore_keyboard_task':('tud_hid_n_keyboard_report','tud_disconnect','keycore_usb_generation'),
			'tud_hid_set_report_cb':('keycore_config_set',),
			'tud_hid_get_report_cb':('keycore_config_get','keycore_keyboard_get')})
	if ram:
		calls['tud_hid_set_report_cb'] += ('keycore_fg16_ctap_received',)
		calls['tud_hid_report_complete_cb'] = ('keycore_fg16_complete',)
		calls['keycore_keyboard_task'] += ('keycore_fg16_ctap_idle',)
		calls['keycore_config_set'] = ('keycore_fg16_ctap_idle',)
	for function,targets in calls.items():
		assembly = subprocess.check_output(['arm-none-eabi-objdump','-d','--disassemble='+function,elf], text=True)
		if any('<'+name+'>' not in assembly for name in targets):
			raise ValueError('Missing evaluation call in '+function)
		if board==FG16 and function in ('main','button_wait','execute_tasks'):
			offsets = [assembly.index('<'+name+'>') for name in targets]
			if sorted(offsets)!=offsets:
				raise ValueError('Unexpected initialization or task order in '+function)


def verify(run, mode, board='pico2',*,ram=False):
	if ram and board!=FG16:
		raise ValueError('RAM editing requires FG16')
	build = run/'output'
	elf_path,uf2_path = build/'pico_fido.elf',build/'pico_fido.uf2'
	elf,uf2 = elf_path.read_bytes(),uf2_path.read_bytes()
	e10 = FG16_E10 if board==FG16 else E10_ADDRESS
	if board==FG16 and (build/'pico_flash_region.ld').read_text().strip()!='FLASH(rx) : ORIGIN = 0x10000000, LENGTH = (16 * 1024 * 1024)':
		raise ValueError('Unexpected FG16 linker Flash')
	used = verify_arm_uf2(uf2,e10)
	elf_size.verify_load_image(uf2[512:], elf, BASE, BUDGET)
	report = elf_size.measure(elf, pico2=True)
	elf_size.require_runtime_stacks(report, pico2=True)
	lines = (run/'firmware.nm').read_text().splitlines()
	if lines!=subprocess.check_output(['arm-none-eabi-nm','-n',elf_path],text=True).splitlines():
		raise ValueError('Stale firmware symbol table')
	sizes = check_rp2350_ram.check(lines, (32768,16384,16384))
	if sizes['heap'] != report['linker_ram']['heap_address_span_bytes']:
		raise ValueError('ELF and nm heap boundaries disagree')
	verify_symbols(lines, mode,board,ram=ram)
	commands = json.loads((build/'compile_commands.json').read_text())
	verify_build(commands,board,ram=ram)
	rp2350_stack.check_options(commands)
	verify_calls(elf_path,board,ram=ram)
	symbols = subprocess.check_output(['arm-none-eabi-nm','-S',elf_path],text=True).splitlines()
	verify_usb_defaults(symbols,elf,mode)
	pages = b''.join(uf2[i+32:i+288] for i in range(512,len(uf2),512))
	guards = rp2350_stack.inspect(elf_path,pages,symbols)
	if board==FG16:
		verify_xip_symbols(symbols,pages,FG16_USB)
	verify_info(subprocess.check_output(['picotool','info','-a',uf2_path], text=True),board,ram=ram,mode=mode)
	frames = json.loads((run/'stack-usage.json').read_text())
	if frames['unbounded_dynamic_frames'] or not frames['frames'] or max(f['bytes'] for f in frames['frames']) >= 8192:
		raise ValueError('Review unbounded or oversized stack frames')
	return {'board':board,'mode':'sss44-ram' if ram else mode,'evaluation_only':True,'secure_boot':False,
		'stack_guards':guards,'firmware_page_bytes':used,'firmware_limit_bytes':BUDGET,'e10_absolute_page':hex(e10),
		'uf2_sha256':hashlib.sha256(uf2).hexdigest(), 'elf_sha256':hashlib.sha256(elf).hexdigest(),
		'largest_reported_frame_bytes':max(f['bytes'] for f in frames['frames']), 'elf':report}


if __name__ == '__main__':
	parser = argparse.ArgumentParser(description=__doc__)
	parser.add_argument('run', type=Path)
	parser.add_argument('mode', choices=('minimal','integrated'))
	parser.add_argument('--board',choices=('pico2',FG16),default='pico2')
	parser.add_argument('--ram',action='store_true')
	args = parser.parse_args()
	try:
		result = verify(args.run, args.mode,args.board,ram=args.ram)
		(args.run/'report.json').write_text(json.dumps(result,indent=2)+'\n')
		print(f"PASS: {args.board} {result['mode']}, {result['firmware_page_bytes']} bytes, SHA256 {result['uf2_sha256']}")
	except (OSError, ValueError, KeyError, subprocess.CalledProcessError) as error:
		parser.error(str(error))

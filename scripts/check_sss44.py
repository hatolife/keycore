#!/usr/bin/env python3
"""0124。入力だけの左右別FG16評価版とUF2の全ページを検査する。"""
import argparse
import hashlib
import json
from pathlib import Path
import re
import subprocess

from check_pico2 import BASE, BUDGET, elf_size, verify_arm_uf2, verify_metadata

E10 = BASE+16*1024*1024-256
FLASH = 'FLASH(rx) : ORIGIN = 0x10000000, LENGTH = (16 * 1024 * 1024)'


def verify_info(text,side):
	if side not in ('left','right') or re.search(r'^ +partition ',text,re.MULTILINE):
		raise ValueError('Unexpected side or partition')
	verify_metadata(text,'rp2350ss_fg16',{'name':'sss44_'+side,'boot2_name':'boot2_w25q080',
		'description':'KeyCore FG16 16MiB input evaluation only'})


# TinyUSB 1インターフェース、Boot Keyboard、EP81の8 B入力だけを許す。
# 固定SDKの弱いベンダー要求コールバックはmovs r0,#0とbx lrだけであることも照合する。
USB = {
	'device':('r','1201000200000040feca0440000100010001'),
	'config':('r','09022200010100803209040000010301010009211101000122410007058103080001'),
	'report':('r','05010906a101050719e029e715002501950875018102950175088101050819012905950575019102950175039101050719002aff00150026ff00950675088100c0'),
	'tud_vendor_control_xfer_cb':('W','00207047')
}


def verify_usb(lines,pages):
	for name,(kind,data) in USB.items():
		entry, = [line.split() for line in lines if line.endswith(' '+name)]
		addr,size,typ,_ = entry
		start = int(addr,16)-BASE
		if typ!=kind or start<0 or int(size,16)*2!=len(data) or pages[start:start+int(size,16)].hex()!=data:
			raise ValueError('Unexpected USB: '+name)


def verify_symbols(lines,side):
	names = {parts[-1] for line in lines if len(parts:=line.split())==3 and parts[1] not in ('u','U')}
	required = {'pio_sm_init','main'}
	prohibited = ('otp_','rom_otp_','cmd_secure','flash_range_','multicore_launch_core1','mbedtls_',
		'keycore_rng_','keycore_presence_','i2c_','hwrng_','tud_cdc_','tud_vendor_','tud_msc_','uart_')
	if side=='left':
		required.update({'tud_task_ext','tud_hid_n_keyboard_report','tud_hid_get_report_cb','tud_disconnect'})
	elif side=='right':
		prohibited += ('tud_','usbd_','tusb_','dcd_')
	else:
		raise ValueError('Unexpected SSS44 role')
	extra = {s for s in names if s.startswith(prohibited)}
	if side=='left':
		# 実体のコードと弱いシンボルであることはverify_usbで検査する。
		extra.discard('tud_vendor_control_xfer_cb')
	if required-names or extra:
		raise ValueError(f'Bad linkage, missing {sorted(required-names)}, prohibited {sorted(extra)}')


def verify_ram(ram):
	if ram['status']!='available' or ram['heap_address_span_bytes']<32768:
		raise ValueError('Missing FG16 RAM layout')
	expected = {'__HeapLimit':0x20080000,'__StackTop':0x20082000,'__StackBottom':0x20081000,
		'__StackOneBottom':0x20081000,'__StackOneTop':0x20081000}
	if any(ram['symbols'].get(name)!=hex(value) for name,value in expected.items()):
		raise ValueError('Unexpected core0 or core1 stack')


def verify(run,side):
	build,name = run/'output','sss44_'+side
	if (build/'pico_flash_region.ld').read_text().strip()!=FLASH:
		raise ValueError('Expected FG16 Flash capacity')
	elf_path,uf2_path = build/(name+'.elf'),build/(name+'.uf2')
	elf,uf2 = elf_path.read_bytes(),uf2_path.read_bytes()
	used = verify_arm_uf2(uf2,E10)
	elf_size.verify_load_image(uf2[512:],elf,BASE,BUDGET)
	report = elf_size.measure(elf,pico2=True)
	verify_ram(report['linker_ram'])
	verify_symbols((run/(name+'.nm')).read_text().splitlines(),side)
	if side=='left':
		lines = subprocess.check_output(['arm-none-eabi-nm','-S',elf_path],text=True).splitlines()
		verify_usb(lines,b''.join(uf2[i+32:i+288] for i in range(512,len(uf2),512)))
	verify_info(subprocess.check_output(['picotool','info','-a',uf2_path],text=True),side)
	frames = json.loads((run/(name+'-frames.json')).read_text())
	largest = max(f['bytes'] for f in frames['frames'])
	if frames['unbounded_dynamic_frames'] or largest>=4096:
		raise ValueError('Review unbounded or oversized stack frames')
	return {'board':'rp2350ss_fg16','side':side,'input_evaluation_only':True,'secure_boot':False,
		'firmware_page_bytes':used,'firmware_limit_bytes':BUDGET,'e10_absolute_page':hex(E10),
		'uf2_sha256':hashlib.sha256(uf2).hexdigest(),'elf_sha256':hashlib.sha256(elf).hexdigest(),
		'largest_reported_frame_bytes':largest,'elf':report}


if __name__ == '__main__':
	parser = argparse.ArgumentParser(description=__doc__)
	parser.add_argument('run',type=Path)
	parser.add_argument('side',choices=('left','right'))
	args = parser.parse_args()
	try:
		report = verify(args.run,args.side)
		(args.run/('sss44_'+args.side+'.json')).write_text(json.dumps(report,indent=2)+'\n')
		print(f"PASS: FG16 {args.side}, {report['firmware_page_bytes']} bytes, SHA256 {report['uf2_sha256']}")
	except (OSError,ValueError,KeyError,subprocess.CalledProcessError) as error:
		parser.error(str(error))

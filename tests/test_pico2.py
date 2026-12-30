"""実機を必要としないPico 2評価版の形式・境界と誤構成の検査。"""
import os
from pathlib import Path
import struct
import subprocess
import sys
import tempfile
import unittest

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT/'scripts'))
import check_pico2 as check
from stage_pico2 import stage


def sample():
	def page(flags,address,index,count,family,data,extra=bytes(220)):
		return struct.pack('<8I',0x0a324655,0x9e5d5157,flags,address,256,index,count,family)+data+extra+bytes.fromhex('306fb10a')
	prelude = page(0xa000,0x103fff00,0,2,0xe48bff57,b'\xef'*256,bytes.fromhex('04e35799')+bytes(216))
	return bytearray(prelude+b''.join(page(0x2000,0x10000000+i*256,i,2,0xe48bff59,bytes([i])*256) for i in range(2)))


class Pico2Test(unittest.TestCase):
	def test_format(self):
		data = sample()
		self.assertEqual(check.verify_uf2(data),512)
		for pos in (0,4,8,12,16,20,24,28,32,287,288,292,507,508,
				512,516,520,524,528,532,536,540,800,1023,1036,1044,1048,1052,1535):
			data[pos] ^= 1
			with self.subTest(pos=pos), self.assertRaises(ValueError):
				check.verify_uf2(data)
			data[pos] ^= 1
		for invalid in (b'',data[:-1],data[:-512],data[512:],data+data[-512:],data[:512]+data[1024:]+data[512:1024],
				data+bytes(check.BUDGET*2)):
			with self.assertRaises(ValueError): check.verify_uf2(invalid)

	def test_load_bytes(self):
		payload = sample()[512:]
		header = struct.pack('<16sHHIIIIIHHHHHH',b'\x7fELF\x01\x01\x01',2,40,1,0,52,0,0,52,32,1,40,0,0)
		# RAM初期値をFlashの物理アドレスで照合する。
		segment = struct.pack('<8I',1,84,0x20000000,0x10000000,512,512,6,4)
		elf = header+segment+bytes(256)+bytes([1])*256
		def verify(): check.elf_size.verify_load_image(payload,elf,check.BASE,check.BUDGET)
		verify()
		payload[32] ^= 1
		with self.assertRaises(ValueError): verify()
		payload = sample()[512:1024]
		with self.assertRaises(ValueError): verify()

	def test_metadata(self):
		text = """ target chip: RP2350
 image type: ARM Secure
 pico_board: pico2
 sdk version: 2.1.1
 binary start: 0x10000000
 build attributes: Release
 partition 0 (A): 00000000->00100000 S(rw) NSBOOT(rw) NS(rw),
 partition 1 (A ob/ 0): 00102000->003fe000 S(rw) NSBOOT(r) NS(-),
 partition 2 (A ob/ 0): 00100000->00102000 S(r) NSBOOT(w) NS(-),
"""
		check.verify_info(text)
		for mode,other in [('integrated','minimal'),('minimal','integrated')]:
			info=text+' name: keycore_pico2_'+mode+'\n'
			check.verify_info(info,mode=mode)
			for invalid in (info.replace(mode,other),text,info+' name: pico_fido\n'):
				with self.assertRaises(ValueError): check.verify_info(invalid,mode=mode)
		for old,new in [('003fe000','00400000'),('NS(-)','NS(r)'),('pico2','pico2_w'),('ARM Secure','RISC-V'),('RP2350','RP2040')]:
			with self.assertRaises(ValueError): check.verify_info(text.replace(old,new))

	def test_library_sections(self):
		flags = ('-mcpu=cortex-m33 -DPICO_RP2350=1 -DKEYCORE_PICO2_EVALUATION=1 '
			'-DKEYCORE_ENTROPY_EXPERIMENTAL_TRNG=1 -DPICO_RAND_ENTROPY_SRC_TRNG=0 '
			'-DPICO_RAND_SEED_ENTROPY_SRC_TRNG=0 -DFORCE_BUTTON_WAIT=1 -DDEBUG_APDU=0')
		commands = [dict(file=f, command=flags) for f in ('otp_disabled.c','rng_service.cpp','runtime_newlib_lock.c')]
		sections = '-ffunction-sections -fdata-sections'
		commands += [dict(file=f, command=sections) for f in ('sha256.c','ecdsa.c','ecp.c')]
		check.verify_build(commands)
		for row in commands[-3:]:
			for flag in sections.split():
				row['command'] = sections.replace(flag,'')
				with self.assertRaises(ValueError): check.verify_build(commands)
			row['command'] = sections

	def test_invalid_options(self):
		for key,value in (('PICO_BOARD','pico'),('PICO_PLATFORM','rp2350-riscv'),('KEYCORE_BOARD_DIR','/'),
				('KEYCORE_ENTROPY_EXPERIMENTAL_ROSC','1'),('KEYCORE_MANAGER_NCM_PREVIEW','1'),
				('KEYCORE_PICO_FIDO_LOCAL_PRESENCE','1'),('KEYCORE_RESERVE_KEYMAP_FLASH','1'),('SECURE_BOOT_PKEY','unused')):
			res = subprocess.run(['sh',str(ROOT/'scripts/build-pico2.sh'),'minimal'],
				env={'PATH':os.environ['PATH'],key:value},capture_output=True,timeout=5)
			self.assertEqual(res.returncode,2,key)

	def test_reject_upstream(self):
		with tempfile.TemporaryDirectory() as tmp:
			root = Path(tmp)
			(root/'.git').mkdir()
			with self.assertRaisesRegex(ValueError,'upstream'): stage(root)

	def test_flash_range(self):
		source = """
#include "pico2_flash.h"
#include <assert.h>
int main(void){
	const uintptr_t start=0x10102000, end=0x103fe000;
	assert(keycore_pico2_sectors(start,end-start));
	assert(keycore_pico2_sectors(end-4096,4096));
	assert(keycore_pico2_data_range(end-1,1));
	assert(!keycore_pico2_data_range(start-1,1));
	assert(!keycore_pico2_data_range(end-1,2));
	assert(!keycore_pico2_data_range(start,SIZE_MAX));
	assert(!keycore_pico2_data_range(UINTPTR_MAX,2));
	assert(!keycore_pico2_sectors(start,0));
	assert(!keycore_pico2_sectors(start+1,4096));
	assert(!keycore_pico2_sectors(start,4095));
	assert(!keycore_pico2_sectors(start-4096,4096));
	assert(!keycore_pico2_sectors(end,4096));
	assert(!keycore_pico2_sectors(end-4096,8192));
	return 0;
}
"""
		with tempfile.TemporaryDirectory() as tmp:
			binary = Path(tmp)/'bounds'
			subprocess.run(['cc','-std=c11','-Wall','-Wextra','-Werror','-I'+str(ROOT/'keycore/platform/rp2350'),
				'-x','c','-','-o',binary],input=source,text=True,check=True)
			subprocess.run([binary],check=True)


if __name__ == '__main__':
	unittest.main()

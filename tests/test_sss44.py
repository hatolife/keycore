"""SSS44のボード・役割・USB・RAMの取り違えを実機なしで拒否する。"""
import os
from pathlib import Path
import struct
import subprocess
import sys
import unittest

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0,str(ROOT/'scripts'))
import check_sss44 as s
import check_pico2
from test_pico2 import sample


class Sss44Test(unittest.TestCase):
	def test_boards(self):
		data = sample()
		with self.assertRaises(ValueError): s.verify_arm_uf2(data,s.E10)
		struct.pack_into('<I',data,12,0x10ffff00)
		self.assertEqual(s.verify_arm_uf2(data,s.E10),512)
		with self.assertRaises(ValueError): check_pico2.verify_uf2(data)
		text = """ target chip: RP2350
 image type: ARM Secure
 name: sss44_left
 description: KeyCore FG16 16MiB input evaluation only
 pico_board: rp2350ss_fg16
 sdk version: 2.1.1
 boot2_name: boot2_w25q080
 binary start: 0x10000000
 build attributes: Release
"""
		s.verify_info(text,'left')
		with self.assertRaises(ValueError): s.verify_info(text,'right')
		for wrong in (text.replace('rp2350ss_fg16','pico2'),text.replace('Secure','Non-Secure'),
				text+' name: sss44_right\n',text+' partition 0 (A): ...\n'):
			with self.assertRaises(ValueError): s.verify_info(wrong,'left')

	def test_roles(self):
		right = ['10000000 T main','10000004 T pio_sm_init']
		left = right+['10000008 T '+x for x in ('tud_task_ext','tud_hid_n_keyboard_report','tud_hid_get_report_cb','tud_disconnect')]
		s.verify_symbols(left,'left')
		s.verify_symbols(right,'right')
		with self.assertRaises(ValueError): s.verify_symbols(right,'left')
		with self.assertRaises(ValueError): s.verify_symbols(left,'right')
		for extra in ('tud_vendor_read','otp_write','cmd_secure','i2c_init','flash_range_erase','multicore_launch_core1'):
			with self.assertRaises(ValueError): s.verify_symbols(left+['10000010 T '+extra],'left')

	def test_usb(self):
		data,lines = bytearray(),[]
		for name,(kind,value) in s.USB.items():
			lines.append(f'{s.BASE+len(data):08x} {len(value)//2:08x} {kind} {name}')
			data.extend(bytes.fromhex(value))
		s.verify_usb(lines,data)
		for i in range(len(data)):
			data[i]^=1
			with self.assertRaises(ValueError): s.verify_usb(lines,data)
			data[i]^=1
		wrong = [line.replace(' W ',' T ') for line in lines]
		for bad in (lines[:-1],lines+lines[:1],wrong):
			with self.assertRaises(ValueError): s.verify_usb(bad,data)

	def test_ram(self):
		values = dict(__HeapLimit='0x20080000',__StackTop='0x20082000',__StackBottom='0x20081000',
			__StackOneBottom='0x20081000',__StackOneTop='0x20081000')
		ram = dict(status='available',heap_address_span_bytes=32768,symbols=values)
		s.verify_ram(ram)
		for name in values:
			with self.assertRaises(ValueError): s.verify_ram(dict(ram,symbols={**values,name:'0x20000000'}))
		with self.assertRaises(ValueError): s.verify_ram(dict(ram,heap_address_span_bytes=32767))

	def test_options(self):
		for key,value in (('PICO_BOARD','pico2'),('PICO_PLATFORM','rp2350-riscv'),('KEYCORE_BOARD_DIR','/'),
				('PICO_FLASH_SIZE_BYTES','4194304'),('PICO_BOARD_HEADER_DIRS','/'),('SECURE_BOOT_PKEY','unused')):
			res = subprocess.run(['sh',str(ROOT/'scripts/build-sss44.sh')],
				env={'PATH':os.environ['PATH'],key:value},capture_output=True,timeout=5)
			self.assertEqual(res.returncode,2,key)


if __name__ == '__main__':
	unittest.main()

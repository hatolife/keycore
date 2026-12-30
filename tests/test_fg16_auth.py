"""0126・0127。固定ステージと実際の左側コードを模擬GPIO・PIO・USBで検査する。"""
import os
import struct
from pathlib import Path
import subprocess
import sys
import tempfile
import unittest

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0,str(ROOT/'scripts'))
import check_pico2 as check
from stage_pico2 import stage


class Fg16Test(unittest.TestCase):
	def test_entry(self):
		for name in ('auth','ram'):
			self.check_entry(str(ROOT/f'scripts/build-sss44-{name}.sh'))

	def check_entry(self,entry):
		for args,env in [(['minimal'],{}),([],{'PICO_BOARD':'pico2'}),([],{'PICO_PLATFORM':'rp2350-riscv'}),
				([],{'KEYCORE_BOARD_DIR':'/'}),([],{'PICO_FLASH_SIZE_BYTES':'4194304'}),
				([],{'PICO_BOARD_HEADER_DIRS':'/'}),([],{'PICO_CONFIG_HEADER_FILES':'X'}),([],{'KEYCORE_PICO_FIDO_LOCAL_PRESENCE':'1'}),
				([],{'KEYCORE_MANAGER_NCM_PREVIEW':'1'}),([],{'SECURE_BOOT_PKEY':'unused'})]:
			with self.subTest(args=args,env=env):
				self.assertEqual(subprocess.run(['sh',entry,*args],env={'PATH':os.environ['PATH'],**env},
					capture_output=True,timeout=5).returncode,2)
		with tempfile.TemporaryDirectory() as temp:
			root = Path(temp)
			with self.assertRaises(ValueError): stage(root,board='other')
			with self.assertRaises(ValueError): stage(root,ram=True)
			(root/'.git').mkdir()
			with self.assertRaises(ValueError): stage(root,board=check.FG16)

	def test_partitions(self):
		text = """ target chip: RP2350
 image type: ARM Secure
 name: sss44_auth_left
 description: KeyCore FG16 16MiB authentication evaluation only
 pico_board: rp2350ss_fg16
 sdk version: 2.1.1
 boot2_name: boot2_w25q080
 binary start: 0x10000000
 build attributes: Release
 un-partitioned space: S(-) NSBOOT(w) NS(-), uf2 { absolute }
 partition 0 (A): 00000000->00100000 S(rw) NSBOOT(rw) NS(rw),
 partition 1 (A ob/ 0): 00102000->003fe000 S(rw) NSBOOT(r) NS(-),
 partition 2 (A ob/ 0): 00100000->00102000 S(r) NSBOOT(w) NS(-),
 partition 3 (A): 003fe000->00ffe000 S(-) NSBOOT(-) NS(-),
"""
		check.verify_info(text,check.FG16)
		editable = text.replace('sss44_auth_left','sss44_ram_left').replace('authentication evaluation','RAM editing evaluation')
		check.verify_info(editable,check.FG16,ram=True)
		with self.assertRaises(ValueError): check.verify_info(text,check.FG16,ram=True)
		with self.assertRaises(ValueError): check.verify_info(editable,check.FG16)
		with self.assertRaises(ValueError): check.verify_info(editable,ram=True)
		with self.assertRaises(ValueError): check.verify_info(text)
		for old,new in [('left','right'),('00ffe000','01000000'),('003fe000','00400000'),('NSBOOT(-)','NSBOOT(r)'),
				('S(-)','S(w)'),('rp2350ss_fg16','pico2'),('absolute','data'),('16MiB','4MiB')]:
			with self.subTest(old=old),self.assertRaises(ValueError):
				check.verify_info(text.replace(old,new),check.FG16)

	def test_usb(self):
		data = bytearray()
		lines = []
		for name,(kind,value) in check.FG16_USB.items():
			lines.append(f'{check.BASE+len(data):08x} {len(value)//2:08x} {kind} {name}')
			data.extend(bytes.fromhex(value))
		check.verify_xip_symbols(lines,data,check.FG16_USB)
		for i in range(len(data)):
			data[i] ^= 1
			with self.assertRaises(ValueError): check.verify_xip_symbols(lines,data,check.FG16_USB)
			data[i] ^= 1
		for mode,length in [('minimal',66),('integrated',91)]:
			elf = bytearray(84+18+length)
			struct.pack_into('<I',elf,28,52)
			struct.pack_into('<HH',elf,42,32,1)
			struct.pack_into('<8I',elf,52,1,84,0x20000000,0x10000000,18+length,18+length,6,4)
			elf[84:111] = bytes.fromhex('12010002000000408a2efe10000901020301090200000001048032')
			lines = ['20000000 00000012 T desc_device',f'20000012 {length:08x} T desc_config']
			check.verify_usb_defaults(lines,elf,mode)
			for i in range(84,len(elf)):
				elf[i] ^= 1
				with self.assertRaises(ValueError): check.verify_usb_defaults(lines,elf,mode)
				elf[i] ^= 1
			with self.assertRaises(ValueError): check.verify_usb_defaults(lines+lines[:1],elf,mode)
			with self.assertRaises(ValueError): check.verify_usb_defaults(lines[1:],elf,mode)
			struct.pack_into('<I',elf,60,0x20000001)
			with self.assertRaises(ValueError): check.verify_usb_defaults(lines,elf,mode)

	def test_linkage(self):
		names = """keycore_rng_initialize keycore_rng_available keycore_rng_reseed keycore_rng_fill
			mbedtls_ctr_drbg_seed mbedtls_ctr_drbg_reseed mbedtls_ctr_drbg_random force_button_wait
			otp_platform_init __wrap___malloc_lock __wrap___malloc_unlock keycore_runtime_try_calloc
			keycore_keyboard_task keycore_presence_begin keycore_presence_poll keycore_presence_end_at
			keycore_fg16_setup keycore_keyboard_get keycore_config_set keycore_config_get keycore_usb_generation
			pio_sm_init tud_hid_n_keyboard_report tud_disconnect tud_hid_set_idle_cb tud_hid_report_failed_cb
			cbor_make_credential cbor_get_assertion cbor_client_pin cmd_authenticate rescue_migrate_keydev led_driver_dummy""".split()
		def verify(symbols,ram=False):
			check.verify_symbols(['10000000 T '+name for name in symbols],'integrated',check.FG16,ram=ram)
		verify(names)
		edit = ['keycore_fg16_ctap_idle','keycore_fg16_ctap_received','keycore_fg16_complete',
			'_ZN5sss4411RamKeyboard','_ZN5sss4410RamMapping','_ZN7keycore12DanceFeature','_ZN7keycore8TapDance']
		verify(names+edit,True)
		for name in edit:
			with self.subTest(name=name),self.assertRaises(ValueError): verify(names+[name])
			with self.subTest(name=name),self.assertRaises(ValueError): verify(set(names+edit)-{name},True)
		for name in names:
			with self.subTest(name=name),self.assertRaises(ValueError): verify(set(names)-{name})
		for name in ('get_bootsel_button','button_task','board_init','led_driver_init_ws2812','phy_save',
				'cmd_reboot_bootsel','cmd_write_config','rescue_select','otp_write','i2c_init','keycore_presence_end'):
			with self.subTest(name=name),self.assertRaises(ValueError): verify(names+[name])

	@unittest.skipUnless(os.environ.get('PICO_FIDO_DIR'),'pinned Pico Fido source required')
	def test_staged_approval(self):
		for ram in (False,True):
			with self.subTest(ram=ram): self.staged_approval(ram)

	def staged_approval(self,ram):
		with tempfile.TemporaryDirectory() as temp:
			work = Path(temp)
			target = work/'product'
			def run(*args):
				subprocess.run(args,check=True,timeout=60)
			run(sys.executable,ROOT/'scripts/prepare-firmware.py',os.environ['PICO_FIDO_DIR'],target,'integrated')
			for script,options in [('stage-entropy.py',[]),('stage-runtime-oom.py',['--recoverable']),
					('stage-runtime-tinycbor.py',[]),('stage_pico2.py',['--board',check.FG16]+(['--ram'] if ram else []))]:
				run(sys.executable,ROOT/'scripts'/script,target,*options)
			sdk = target/'pico-keys-sdk/src'
			button = (sdk/'button.c').read_text()
			hid = (sdk/'usb/hid/hid.c').read_text()
			self.assertEqual('KEYCORE_FG16_RAM_EVALUATION' in (target/'CMakeLists.txt').read_text(),ram)
			self.assertEqual('keycore_fg16_ctap_received' in hid,ram)
			if ram:
				# 実際に生成したコールバックの振分け処理を借り、後続の上流処理は模擬する。
				def extract(first,last):
					i = hid.index(first)
					return hid[i:hid.index(last,i)]
				(work/'hid.inc').write_text(
					extract('extern uint16_t keycore_keyboard_get','    // TODO not Implemented')+'    return 0;\n}\n'+
					extract('extern void keycore_fg16_complete','    //printf("report_complete')+'}\n'+
					extract('extern void keycore_fg16_ctap_received','    // This example')+'}\n')

			for forbidden in ('picok_get_bootsel_button','picok_board_button_read','multicore_lockout','button_task('):
				self.assertNotIn(forbidden,button)
			self.assertIn('keycore_presence_poll(false, now)',button)
			desc = (sdk/'usb/usb_descriptors.c').read_text()
			self.assertIn('TUD_HID_REPORT_DESC_KEYBOARD()',desc)
			self.assertIn('ITF_KEYBOARD + 6, HID_ITF_PROTOCOL_KEYBOARD',desc)
			self.assertIn('EPNUM_HID_KB, 8, 5',desc)
			self.assertIn('MAX_USB_POWER       100',desc)
			self.assertNotIn('TUSB_DESC_CONFIG_ATT_REMOTE_WAKEUP',desc)
			flash = (sdk/'fs/low_flash.c').read_text()
			self.assertIn('rxbuf[1] != 0xef || rxbuf[2] != 0x40 || rxbuf[3] != 0x18',flash)
			self.assertIn('keycore_pico2_data_range(addr, data.len)',flash)
			self.assertEqual(flash.count('keycore_pico2_sectors('),3)
			start = button.index('int button_wait(void) {')
			(work/'button_wait.inc').write_text(button[start:button.index('\n}\n',start)+3])
			(work/'hardware').mkdir()
			(work/'hardware/gpio.h').write_text('#include <pico/stdlib.h>\n')
			fake = ROOT/'tests/fg16'
			keycore = ROOT/'keycore'
			include = ['-I'+str(path) for path in [work,ROOT/'tests/fake',ROOT/'tests/fake_pio',
				keycore/'include',keycore/'auth',keycore/'platform/rp2040']]
			include += ['-I'+str(keycore/'modules'/module) for module in
				('matrix','debounce','split','keyboard_hid','configuration','dynamic_keymap','layer','tap_hold','tap_dance')]
			flags = ['-Wall','-Wextra','-Werror','-fsanitize=address,undefined','-fno-pie',
				'-fno-omit-frame-pointer','-DKEYCORE_FG16_EVALUATION=1']
			if ram:
				flags.append('-DKEYCORE_FG16_RAM_EVALUATION=1')
			for cc,cxx in [('gcc','g++'),('clang','clang++')]:
				with self.subTest(cxx=cxx):
					obj = work/(cc+'.o')
					run(cc,'-std=c11',*flags,*include,'-c',fake/'approval.c','-o',obj)
					run(cxx,'-std=c++14',*flags,*include,'-include',fake/'board_fixture.hpp',
						fake/'approval.cpp',obj,keycore/'examples/sss44/auth_keyboard.cpp',
						keycore/'auth/usb_generation.cpp',keycore/'auth/physical_presence_bridge.cpp',
						'-no-pie','-o',work/cxx)
					run(work/cxx)


if __name__=='__main__':
	unittest.main()

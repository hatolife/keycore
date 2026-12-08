import base64
import json
from pathlib import Path
import shutil
import struct
import subprocess
import sys
import unittest
import zlib

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / 'tools'))
from history_backup_image import BOARD, ENTRY_BYTES, IMAGE_BYTES, extract_entry, inspect_image, inspect_section, make_section
from import_vial_history import convert_history
from keymap_history import History
from selective_backup import decode, export, export_device_entry, export_device_history, packed, plan_import


def fixture():
	# 既存Vial変換器で非空KCTDを含むKCHIを生成し、C++のKCH/KCE仕様に従って収録する。
	vial = dict(version=1, layout=[[['KC_A']*44] for _ in range(5)], tap_dance=[['KC_A', 'KC_NO', 'KC_B', 'KC_C', 175]])
	vial['layout'][0][0][0] = 'TD(0)'
	vial['layout'][1][0][1] = 'TD(0)'
	image, _ = convert_history(vial)
	def entry(ident, flags, name):
		label = name.encode('utf-8')
		return struct.pack('<IBB2x32s24x', ident, flags, len(label), label) + image
	active = entry(10, 3, '現用🦜')
	other = entry(20, 12, '復帰用')
	whole = struct.pack('<4s7I', b'KCH\x01', BOARD, 22, 3, 3, 2, IMAGE_BYTES, 0) + active + other + bytes(8*ENTRY_BYTES)
	single = struct.pack('<4sIII', b'KCE\x01', BOARD, IMAGE_BYTES, 0) + other
	return image, whole, single


def compact_fixture(tap_on_press=False):
	_, whole, _ = fixture()
	image = whole[96:96+IMAGE_BYTES]; n = struct.unpack_from('<I',image,12)[0]
	# 予約されていない物理キー30のOne Shotを含むKCIXを生成する。
	ext = struct.pack('<4sBBBBI8B',b'KCIX',5 if tap_on_press else 1,44,5,128 if tap_on_press else 0,BOARD,0,0,1,0,30,64,0,0)+struct.pack('<BBBBI',30,2,0,0,1000)
	ext += struct.pack('<I',zlib.crc32(ext))
	entries = []
	for i in range(2):
		p = 32+i*ENTRY_BYTES
		entries.append(whole[p:p+40]+struct.pack('<II16x',n,len(ext))+image[16:912]+image[912:912+n]+ext)
	body = b''.join(entries)
	data = (struct.pack('<4s7I',b'KCH\x02',BOARD,22,3,3,2,32+len(body),0)+body).ljust(len(whole),b'\0')
	complete = (struct.pack('<4sB3xIII4x',b'KCHI',2,896,n,len(ext))+image[16:912+n]+ext).ljust(3072,b'\0')
	single = struct.pack('<4sIII',b'KCE\x02',BOARD,3072,0)+entries[1][:40]+bytes(24)+complete
	return data,single


def malformed_compact(data):
	n, x = struct.unpack_from('<II',data,72); at=32+960+n
	for offset in (24,28,38,71,72,76,80,32+64,len(data)-1):
		bad=bytearray(data);bad[offset]^=255;yield bytes(bad)
	for offset,value in ((20,18),(21,0),(22,5),(23,1),(27,255),(16,0),(17,30)):
		bad=bytearray(data);bad[at+offset]=value
		struct.pack_into('<I',bad,at+x-4,zlib.crc32(bad[at:at+x-4]))
		yield bytes(bad)


def malformed(whole):
	# CRCを再計算した不正アクションも検証する。CRC一致だけでは受理しない。
	start = 32 + 64
	dance = start + 912
	for offset, value in ((0,0),(3,2),(4,0),(8,0),(12,10),(16,0),(20,11),(24,0),(28,1),(32,0),(36,2),(37,33),(38,1),(40,0xff),(39,1),(72,1),(32+ENTRY_BYTES,10),(32+ENTRY_BYTES+4,3),(32+2*ENTRY_BYTES,1),(start+4,2),(start+5,1),(start+8,0),(start+12,0),(start+16,0),(start+912,0),(start+1951,1)):
		bad = bytearray(whole)
		bad[offset] = value
		if bytes(bad) != whole:
			yield bytes(bad)
	for offset, value in ((2,5),(3,1),(4,0),(5,2),(8,1),(19,2),(24,1)):
		bad = bytearray(whole)
		bad[dance+12+offset] = value
		length = struct.unpack_from('<I', bad, start+12)[0]
		struct.pack_into('<I', bad, dance+length-4, zlib.crc32(bad[dance:dance+length-4]))
		yield bytes(bad)


class DeviceHistoryBackupTest(unittest.TestCase):
	def test_images(self):
		_, whole, single = fixture()
		info = inspect_image(whole)
		self.assertEqual((info['revision'], info['history_limit'], info['profile_limit']), (22, 3, 3))
		self.assertEqual(info['items'][0]['name'], '現用🦜')
		self.assertTrue(info['items'][0]['active'])
		self.assertTrue(info['items'][1]['protected'])
		self.assertTrue(info['items'][1]['recovery_required'])
		self.assertEqual(inspect_image(single, True)['items'], info['items'][1:])
		self.assertEqual(inspect_section(make_section(whole)), info)
		for bad in malformed(whole):
			with self.subTest(offset=next(i for i,(a,b) in enumerate(zip(whole,bad)) if a!=b)), self.assertRaises(ValueError):
				inspect_image(bad)
		for bad in (whole[:-1], whole+b'\0', single):
			with self.assertRaises(ValueError):
				inspect_image(bad)
		for offset,value in ((3,2),(4,0),(8,0),(12,1),(16,0),(20,2),(21,33),(24,0xff),(16+64+1951,1)):
			bad=bytearray(single);bad[offset]=value
			with self.assertRaises(ValueError):
				inspect_image(bytes(bad), True)

	def test_compact(self):
		whole,single = compact_fixture()
		self.assertEqual(inspect_image(whole)['items'][1:],inspect_image(single,True)['items'])
		self.assertEqual(extract_entry(whole,20),single)
		self.assertEqual(base64.b64decode(decode(export_device_entry(whole,20))['revision']['image']),single)
		for bad in malformed_compact(whole):
			with self.assertRaises(ValueError): inspect_image(bad)
			with self.assertRaises(ValueError): extract_entry(bad,20)

	def test_compact_tap_on_press(self):
		whole,single = compact_fixture(True)
		self.assertEqual(extract_entry(whole,20),single)
		self.assertEqual(inspect_image(whole)['items'][1:],inspect_image(single,True)['items'])
		n,x=struct.unpack_from('<II',whole,72); at=32+960+n
		for offset,value in ((4,4),(4,6),(7,0),(7,127),(7,229),(7,255)):
			bad=bytearray(whole);bad[at+offset]=value
			struct.pack_into('<I',bad,at+x-4,zlib.crc32(bad[at:at+x-4]))
			with self.assertRaises(ValueError): inspect_image(bad)

	def test_document_selection(self):
		image, whole, single = fixture()
		inventory = dict(version=1, items=[])
		history = History(image[16:912], saved_at='2026-12-03T00:00:00Z')
		old = history.encode()
		for kind, raw in (('keyboard',whole),('revision',single)):
			data = export_device_history(kind,raw)
			self.assertEqual(set(decode(data)), {kind})
			self.assertEqual(base64.b64decode(decode(data)[kind]['image']),raw)
			with self.assertRaisesRegex(ValueError,'authorized device import'):
				plan_import(data,[kind],history,inventory)
			data = export_device_history(kind,raw,inventory)
			plan = plan_import(data,['inventory'],history,inventory)
			self.assertEqual(plan['before'],plan['after'])
			self.assertEqual(history.encode(),old)
			doc = json.loads(data);doc['sections'][kind]['image']='!'
			with self.assertRaises(ValueError):
				plan_import(packed(doc),['inventory'],history,inventory)
		self.assertEqual(decode(export(['keyboard'],history))['keyboard']['version'],1)
		with self.assertRaises(ValueError):
			export_device_history('revision',whole)
		with self.assertRaises(ValueError):
			export_device_history('keyboard',single)

	def test_single_extraction(self):
		_, whole, single = fixture()
		self.assertEqual(extract_entry(whole,20),single)
		self.assertEqual(set(decode(export_device_entry(whole,20))),{'revision'})
		self.assertEqual(base64.b64decode(decode(export_device_entry(whole,20))['revision']['image']),single)
		self.assertEqual(inspect_image(extract_entry(whole,10),True)['items'][0]['id'],10)
		for ident in (0,True,99,-1,2**32,'20'):
			with self.assertRaises(ValueError):
				extract_entry(whole,ident)
		for bad in malformed(whole):
			with self.assertRaises(ValueError):
				extract_entry(bad,20)

	@unittest.skipUnless(shutil.which('node'), 'Node.js not available')
	def test_browser_equivalence(self):
		_, whole, single = fixture()
		cases = []
		compact,one=compact_fixture()
		for kind,raw in [('keyboard',whole),('revision',single),('keyboard',compact),('revision',one)]+[('keyboard',bad) for bad in [*malformed(whole),*malformed_compact(compact)]]:
			section = dict(version=2,image=base64.b64encode(raw).decode('ascii'))
			doc = dict(version=1,sections={kind:section,'inventory':dict(version=1,items=[])})
			try:
				decode(packed(doc)); expected=inspect_section(section,kind=='revision')
			except ValueError:
				expected=None
			cases.append(dict(doc=doc,kind=kind,expected=expected,entry=make_section(extract_entry(raw,20),True) if expected and kind=='keyboard' else None))
		script = '''const fs=require('node:fs'),vm=require('node:vm'),assert=require('node:assert/strict');
const backup=vm.runInThisContext(['kckm.js','kcix.js','backup_document.js'].map(p=>fs.readFileSync('configurator/'+p,'utf8')).join('\\n')+'\\n;RecoveryBackup;');
const pack=d=>new TextEncoder().encode(JSON.stringify(d));
for(const {doc,kind,expected,entry} of JSON.parse(fs.readFileSync(0,'utf8'))){
 if(expected===null){assert.throws(()=>backup.decode(pack(doc)));continue;}
 const value=backup.decode(pack(doc));assert.deepEqual(backup.deviceHistory(value.sections[kind],kind==='revision'),expected);
 const selected=backup.decode(backup.select(value,[kind]));assert.deepEqual(Object.keys(selected.sections),[kind]);assert.equal(selected.sections[kind].image,doc.sections[kind].image);
 const inventory=backup.decode(backup.select(value,['inventory']));assert.deepEqual(Object.keys(inventory.sections),['inventory']);
 if(entry!==null){
  const one=backup.decode(backup.select(value,['keyboard'],20));assert.deepEqual(Object.keys(one.sections),['revision']);assert.equal(one.sections.revision.image,entry.image);
  const mixed=backup.decode(backup.select(value,['keyboard','inventory'],20));assert.deepEqual(Object.keys(mixed.sections),['revision','inventory']);assert.equal(mixed.sections.revision.image,entry.image);
  for(const id of [0,99,true,-1,2**32,'20'])assert.throws(()=>backup.select(value,['keyboard'],id));
 }
 assert.throws(()=>backup.select(value,['inventory'],20));
}
'''
		result=subprocess.run(['node','-e',script],cwd=ROOT,input=json.dumps(cases),text=True,capture_output=True)
		self.assertEqual(result.returncode,0,result.stderr)


if __name__ == '__main__':
	unittest.main()

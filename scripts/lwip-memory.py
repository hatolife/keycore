#!/usr/bin/env python3
"""固定RP2040 lwIPの数値取得とELF照合。"""
import argparse
import hashlib
import json
from pathlib import Path
import runpy
import sys

POOLS = ('UDP_PCB', 'TCP_PCB', 'TCP_PCB_LISTEN', 'TCP_SEG', 'REASSDATA', 'FRAG_PBUF', 'SYS_TIMEOUT', 'PBUF', 'PBUF_POOL')
FIELDS = ('avail', 'used', 'max', 'err', 'illegal')


def capture(read, digest):
	# 固定版の型・全プールの対応を検査し、数値フィールド以外は出力しない。
	for table in ('memp_pools', 'lwip_stats.memp'):
		if read(f'sizeof({table}) / sizeof({table}[0])') != len(POOLS):
			raise ValueError('Unsupported lwIP pool table')
	bits = 8*read('sizeof(lwip_stats.mem.err)')
	if bits not in (16, 32) or read('sizeof(lwip_stats.mem.illegal)')*8 != bits:
		raise ValueError('Unsupported lwIP counter width')
	def stats(expr):
		return {field:read(f'{expr}.{field}') for field in FIELDS}
	pools, seen = {}, set()
	for i, name in enumerate(POOLS):
		desc = 'memp_'+name
		if read(f'memp_pools[{i}]') != read('&'+desc):
			raise ValueError('Unexpected lwIP pool order')
		ptr = read(desc+'.stats')
		if not 0x20000000 <= ptr <= 0x20042000-read('sizeof(lwip_stats.mem)') or ptr in seen or read(f'lwip_stats.memp[{i}]') != ptr:
			raise ValueError('Unavailable or inconsistent lwIP pool stats')
		seen.add(ptr)
		pools[name] = dict(stats(f'(*lwip_stats.memp[{i}])'), count=read(desc+'.num'), element_bytes=read(desc+'.size'))
	return {'version':1, 'elf_sha256':digest, 'counter_bits':bits, 'heap':stats('lwip_stats.mem'), 'pools':pools}


def validate(snapshot, static, digest):
	# ELFの固定領域に拘束して観測値を検査する。実行時使用量と静的予約量を加算しない。
	if not isinstance(snapshot, dict) or set(snapshot) != {'version','elf_sha256','counter_bits','heap','pools'} or type(snapshot['version']) is not int or snapshot['version'] != 1 or snapshot['elf_sha256'] != digest or type(snapshot['counter_bits']) is not int or snapshot['counter_bits'] not in (16,32):
		raise ValueError('Invalid snapshot version, ELF hash or counter width')
	if static['status'] != 'available':
		raise ValueError('Static lwIP backing unavailable')
	backing = {obj['name']:obj['bytes'] for obj in static['objects']}
	if set(backing) != {'ram_heap'} | {'memp_memory_'+name+'_base' for name in POOLS} or not isinstance(snapshot['pools'],dict) or set(snapshot['pools']) != set(POOLS):
		raise ValueError('Unsupported lwIP pool set')
	errors, missing = [], []
	def check(name, record, capacity, extra=()):
		if not isinstance(record,dict) or set(record) != set(FIELDS)|set(extra) or any(type(v) is not int or not 0 <= v <= 0xffffffff for v in record.values()):
			raise ValueError('Invalid numeric fields: '+name)
		if any(record[key] >= 1<<snapshot['counter_bits'] for key in ('err','illegal')):
			raise ValueError('Invalid counter width: '+name)
		if record['err'] or record['illegal']:
			errors.append(name+': nonzero error counters')
		if not record['avail']:
			missing.append(name+': capacity not initialized')
		if not record['used'] <= record['max'] <= record['avail'] <= capacity:
			errors.append(name+': inconsistent capacity or usage')
	check('heap',snapshot['heap'],backing['ram_heap'])
	for name in POOLS:
		record = snapshot['pools'][name]
		bound = backing['memp_memory_'+name+'_base']
		check(name,record,bound,('count','element_bytes'))
		if not record['count'] or not record['element_bytes'] or record['count']*record['element_bytes'] > bound or record['avail'] not in (0,record['count']):
			errors.append(name+': inconsistent pool descriptor')
	return {'status':'observed_error' if errors else 'incomplete' if missing else 'observed_zero_counters', 'errors':errors, 'missing':missing, 'heap':snapshot['heap'], 'pools':snapshot['pools'], 'note':'Heap units are bytes; pools are object counts. Error counters can wrap. Zero does not establish no failures or hardware acceptance. Confirm both cores halted, matching programmed firmware, workload and reset history.'}


def main():
	p = argparse.ArgumentParser(description=__doc__)
	p.add_argument('snapshot',type=Path)
	p.add_argument('elf',type=Path)
	a = p.parse_args()
	try:
		data = a.elf.read_bytes()
		static = runpy.run_path(str(Path(__file__).with_name('elf-size.py')))['measure'](data,True)['lwip_pools']
		snapshot = runpy.run_path(str(Path(__file__).with_name('runtime-memory-report.py')))['read_json'](a.snapshot)
		result = validate(snapshot,static,hashlib.sha256(data).hexdigest())
	except (OSError,ValueError) as e:
		print(e,file=sys.stderr)
		return 3
	print(json.dumps(result,indent=2))
	return {'observed_zero_counters':0,'observed_error':1,'incomplete':2}[result['status']]


try:
	import gdb
except ImportError:
	gdb = None

if gdb is not None:
	class LwipMemory(gdb.Command):
		def __init__(self):
			super().__init__('keycore-lwip-memory-json',gdb.COMMAND_DATA)
		def invoke(self,arg,from_tty):
			# 停止・再開・書込み・関数呼出しを行わない。両コア停止は操作者が確認する。
			try:
				if arg.strip() or not gdb.current_progspace().filename:
					raise ValueError('Load matching ELF and halt both cores first')
				digest = hashlib.sha256(Path(gdb.current_progspace().filename).read_bytes()).hexdigest()
				value = capture(lambda expr:int(gdb.parse_and_eval(expr)),digest)
			except (OSError,ValueError,gdb.error) as e:
				raise gdb.GdbError(str(e)) from e
			gdb.write(json.dumps(value)+'\n')
	LwipMemory()
elif __name__ == '__main__':
	sys.exit(main())

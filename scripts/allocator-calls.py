#!/usr/bin/env python3
"""ARM ELFの割当関連シンボルへの直接呼出し・分岐と間接分岐候補を集計する。"""
import argparse
from collections import Counter, defaultdict
import hashlib
import json
from pathlib import Path
import re
import subprocess
import sys

TARGETS = re.compile(r'(?:__wrap_(?:malloc|calloc|free|realloc|_sbrk|__malloc_lock|__malloc_unlock)|_?(?:malloc|calloc|free|realloc)(?:_r)?|_sbrk(?:_r)?|__malloc_(?:lock|unlock)|mem_(?:malloc|free|trim)|memp_(?:malloc|free)|pbuf_(?:alloc|free|realloc)|_Z(?:n[wa]|d[la]).*|keycore_runtime_(?:try_calloc|calloc|malloc|free|realloc))')
HEADER = re.compile(r'^[0-9a-fA-F]+ <(.+)>:$')
CONDITION = r'(?:eq|ne|cs|hs|cc|lo|mi|pl|vs|vc|hi|ls|ge|lt|gt|le|al)'
BRANCH = re.compile(
	r'^\s*[0-9a-fA-F]+:\s+(?:(?:blx|bl|b)(?:' + CONDITION + r')?(?:\.[wn])?\s+'
	r'|cbn?z\s+r[0-7],\s*)(?:0x)?[0-9a-fA-F]+\s+<([^>]+)>'
)
OFFSET = re.compile(r'[+-]0x[0-9a-fA-F]+$')
INDIRECT = re.compile(r'^\s*[0-9a-fA-F]+:\s+(blx|bx)(?:' + CONDITION + r')?(?:\.[wn])?\s+(r(?:1[0-4]|[0-9])|ip|sp|lr|fp|sl|sb)(?=\s|$)')


def measure(lines):
	# 直接分岐先と、行先不明の間接分岐候補は別集計する。
	calls = defaultdict(Counter)
	indirect = {'blx':Counter(),'bx':Counter()}
	caller = None
	headers = 0
	for line in lines:
		if line.startswith('Disassembly of section '):
			caller = None
		match = HEADER.fullmatch(line.rstrip())
		if match:
			caller = match[1]
			headers += 1
			continue
		match = BRANCH.match(line)
		if match and not OFFSET.search(match[1]) and TARGETS.fullmatch(match[1]):
			if caller is None:
				raise ValueError('Branch without symbol header')
			calls[match[1]][caller] += 1
		match = INDIRECT.match(line)
		if match and not (match[1] == 'bx' and match[2] in ('lr','r14')):
			if caller is None:
				raise ValueError('Indirect branch without symbol header')
			indirect[match[1]][caller] += 1
	if not headers:
		raise ValueError('No disassembly symbol headers found')
	return {'targets':{name:{'sites':sum(counts.values()),'callers':dict(sorted(counts.items()))} for name,counts in sorted(calls.items())},
		'indirect_candidates':{name:{'sites':sum(counts.values()),'callers':dict(sorted(counts.items()))} for name,counts in sorted(indirect.items())},
		'note':'Direct BL/BLX/B/CBZ/CBNZ targets and separate register BLX/BX candidates (excluding BX LR). Indirect destinations are unknown; candidates are not allocator calls. Other indirect transfers, aliases, veneers and inlining can be missed. Counts are static sites, not runtime counts. No addresses or memory contents.'}


def main():
	p = argparse.ArgumentParser(description=__doc__)
	p.add_argument('elf',type=Path)
	p.add_argument('--objdump',default='llvm-objdump')
	a = p.parse_args()
	try:
		digest = hashlib.sha256(a.elf.read_bytes()).hexdigest()
		result = subprocess.run([a.objdump,'-d','--no-show-raw-insn',str(a.elf)],check=True,capture_output=True,text=True)
		if 'file format elf32-littlearm' not in result.stdout:
			raise ValueError('Unsupported disassembly format')
		report = measure(result.stdout.splitlines())
		if hashlib.sha256(a.elf.read_bytes()).hexdigest() != digest:
			raise ValueError('ELF changed during audit')
		report['elf_sha256'] = digest
	except (OSError,ValueError,subprocess.CalledProcessError) as e:
		print(e,file=sys.stderr)
		return 1
	print(json.dumps(report,indent=2))
	return 0


if __name__ == '__main__':
	sys.exit(main())

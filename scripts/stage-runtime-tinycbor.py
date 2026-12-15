#!/usr/bin/env python3
"""固定TinyCBORの文字列複製に割当失敗試験用フックを接続する。"""
import argparse
from pathlib import Path
import sys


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


def main():
	p = argparse.ArgumentParser(description=__doc__)
	p.add_argument('stage',type=Path)
	a = p.parse_args()
	try:
		path = a.stage / TINYCBOR_DUP
		path.write_text(patch_tinycbor_dup(path.read_text(encoding='utf-8')),encoding='utf-8')
	except (OSError,ValueError) as e:
		print(e,file=sys.stderr)
		return 1
	return 0


if __name__=='__main__':
	sys.exit(main())

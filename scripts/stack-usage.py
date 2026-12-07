#!/usr/bin/env python3
"""GCCの関数単位スタック使用量を集計する。コールチェーンの最大値ではない。"""
import argparse
import json
from pathlib import Path
import sys


def measure(root):
	files = sorted(root.rglob('*.su'))
	if not files:
		raise ValueError('No GCC stack-usage files found')
	frames = []
	for path in files:
		for line in path.read_text(encoding='utf-8', errors='strict').splitlines():
			if not line.strip():
				continue
			parts = line.rsplit('\t', 2)
			if len(parts) != 3 or not parts[0] or not parts[1].isascii() or not parts[1].isdigit() or parts[2] not in ('static','dynamic','dynamic,bounded'):
				raise ValueError('Invalid stack usage record: '+str(path.relative_to(root)))
			frames.append({'function':parts[0], 'bytes':int(parts[1]), 'kind':parts[2], 'unit':path.relative_to(root).as_posix()})
	if not frames:
		raise ValueError('No GCC stack-usage records found')
	frames.sort(key=lambda r:(-r['bytes'],r['unit'],r['function'],r['kind']))
	return {'files':len(files), 'functions':len(frames), 'unbounded_dynamic_frames':sum(r['kind']=='dynamic' for r in frames),
		'frames':frames, 'note':'Compiler-reported per-function frame size only. Excludes unreported functions, indirect call chains, IRQ nesting, and runtime high-water usage.'}


def main():
	p = argparse.ArgumentParser(description=__doc__)
	p.add_argument('build', type=Path)
	p.add_argument('--output', type=Path, required=True)
	a = p.parse_args()
	try:
		r = measure(a.build)
		a.output.write_text(json.dumps(r, ensure_ascii=False, indent=2)+'\n', encoding='utf-8')
		print('Stack usage: {} records in {} files; {} unbounded dynamic frames'.format(r['functions'],r['files'],r['unbounded_dynamic_frames']))
		for frame in r['frames'][:10]:
			print('{} B {} {}'.format(frame['bytes'],frame['kind'],frame['function']))
	except (OSError,ValueError) as e:
		print(e,file=sys.stderr)
		return 1
	return 0


if __name__ == '__main__':
	sys.exit(main())

#!/usr/bin/env python3
"""RP2040評価版の数値スナップショットを検査する。"""
import argparse
import json
from pathlib import Path
import sys

STACK_FIELDS = 'capacity painted_words peak samples launches invalid bottom_touched'.split()
HEAP_FIELDS = ('capacity current peak requests failed invalid budget budget_rejected arena allocated '
	'allocated_peak free_bytes free_blocks allocation_samples allocation_invalid try_requests try_failed').split()
UINT32_MAX = (1 << 32) - 1


def read_json(path):
	# 重複キーによる測定値の読み替えを拒否する。
	def unique(pairs):
		obj = {}
		for key, value in pairs:
			if key in obj:
				raise ValueError(f'duplicate field: {key}')
			obj[key] = value
		return obj
	return json.loads(path.read_text(encoding='utf-8'), object_pairs_hook=unique)


def uint32(value):
	return type(value) is int and 0 <= value <= UINT32_MAX


def fields(obj, expected, name):
	if not isinstance(obj, dict) or set(obj) != set(expected) or not all(uint32(value) for value in obj.values()):
		raise ValueError(f'invalid {name} fields')


def report(snapshot, elf):
	if not isinstance(snapshot, dict) or set(snapshot) != {'version', 'stack', 'heap'} or type(snapshot['version']) is not int or snapshot['version'] != 3:
		raise ValueError('version 3 snapshot required')
	stacks, heap = snapshot['stack'], snapshot['heap']
	if not isinstance(stacks, list) or len(stacks) != 2:
		raise ValueError('two stack records required')
	for i, stack in enumerate(stacks):
		fields(stack, STACK_FIELDS, f'stack[{i}]')
	fields(heap, HEAP_FIELDS, 'heap')
	linker = elf.get('linker_ram') if isinstance(elf, dict) else None
	if not isinstance(linker, dict) or linker.get('status') != 'available':
		raise ValueError('ELF linker bounds unavailable')
	layout = linker.get('stacks')
	span = linker.get('heap_address_span_bytes')
	if not uint32(span) or span > 270336 or not isinstance(layout, list) or len(layout) != 2:
		raise ValueError('invalid ELF linker bounds')
	for i, record in enumerate(layout):
		if not isinstance(record, dict) or type(record.get('core')) is not int or record['core'] != i or type(record.get('linker_reserved_bytes')) is not int or record['linker_reserved_bytes'] != (8192, 16384)[i]:
			raise ValueError('expected RP2040 8/16KiB evaluation stacks')
	if not 0 < span <= 270336 - 8192 - 16384:
		raise ValueError('invalid heap span')
	errors, missing, stack_results = [], [], []
	for i, stack in enumerate(stacks):
		name = f'core{i}'
		capacity = layout[i]['linker_reserved_bytes']
		if stack['invalid'] or stack['bottom_touched']:
			errors.append(f'{name}: invalid or bottom touched')
		# beginは64Bの未塗布領域を残し、その領域もpeakへ計上する。
		consistent = (stack['capacity'] in (0, capacity) and stack['peak'] <= stack['capacity'] and not stack['peak'] % 4
			and stack['painted_words'] <= max(0, stack['capacity']//4-16)
			and (not stack['painted_words'] or stack['peak'] >= stack['capacity']-4*stack['painted_words'])
			and (not stack['samples'] or stack['launches'])
			and (not stack['capacity'] or stack['peak'] < stack['capacity'] or stack['bottom_touched']))
		if not consistent:
			errors.append(f'{name}: inconsistent bounds')
		if not stack['capacity'] or not stack['samples'] or not stack['launches'] or not stack['painted_words']:
			missing.append(f'{name}: stack samples unavailable')
		stack_results.append({'core': i, 'reserved_bytes': capacity, 'observed_peak_bytes': stack['peak'],
			'observed_remaining_bytes': capacity-stack['peak'] if consistent and stack['capacity'] == capacity and stack['samples'] and stack['launches'] and stack['painted_words'] and not stack['invalid'] and not stack['bottom_touched'] and stack['peak'] <= capacity else None})
	if heap['invalid'] or heap['allocation_invalid']:
		errors.append('heap: invalid metrics')
	if heap['failed'] or heap['budget_rejected'] or heap['try_failed']:
		errors.append('heap: allocation or budget failure observed')
	if (heap['capacity'] not in (0, span) or heap['current'] > heap['peak'] or heap['peak'] > heap['capacity'] or heap['peak'] > heap['budget'] or heap['budget'] > heap['capacity'] or heap['failed'] > heap['requests'] or heap['budget_rejected'] > heap['failed'] or heap['try_failed'] > heap['try_requests'] or heap['allocated'] > heap['allocated_peak'] or heap['allocated_peak'] > span or heap['arena'] > span or heap['allocated'] > heap['arena'] or heap['free_bytes'] > heap['arena']-heap['allocated']):
		errors.append('heap: inconsistent bounds or counters')
	# 割当器の観測値が観測済みヒープ拡張の最大値を越えれば、計測経路や取得状態を再確認する。
	if heap['requests'] and heap['allocation_samples'] and max(heap['arena'], heap['allocated_peak']) > heap['peak']:
		errors.append('heap: allocator exceeds observed extension peak')
	if not heap['capacity'] or not heap['requests'] or not heap['allocation_samples']:
		missing.append('heap: extension or allocation samples unavailable')
	status = 'observed_no_error'
	if missing:
		status = 'incomplete'
	if errors:
		status = 'observed_error'
	return {'status': status, 'errors': errors, 'missing': missing, 'stacks': stack_results,
		'heap': {'linker_span_bytes': span, 'observed_peak_bytes': heap['peak'], 'effective_budget_bytes': heap['budget'],
			'allocated_peak_bytes': heap['allocated_peak'], 'sampled_free_bytes': heap['free_bytes'], 'sampled_free_blocks': heap['free_blocks']},
		'note': 'Observed counters only; not hardware acceptance or a safe RAM budget. Confirm matching firmware, workload, sampling limits and independent pools separately.'}


def main():
	p = argparse.ArgumentParser(description=__doc__)
	p.add_argument('snapshot', type=Path)
	p.add_argument('elf_size', type=Path)
	a = p.parse_args()
	try:
		result = report(read_json(a.snapshot), read_json(a.elf_size))
	except (OSError, ValueError) as error:
		print(error, file=sys.stderr)
		return 3
	print(json.dumps(result, indent=2))
	return {'observed_no_error': 0, 'observed_error': 1, 'incomplete': 2}[result['status']]


if __name__ == '__main__':
	sys.exit(main())

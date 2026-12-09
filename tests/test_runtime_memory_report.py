import copy
import importlib.util
import json
from pathlib import Path
import re
import subprocess
import sys
import tempfile
import unittest

ROOT = Path(__file__).resolve().parents[1]
SPEC = importlib.util.spec_from_file_location('report', ROOT/'scripts/runtime-memory-report.py')
MODULE = importlib.util.module_from_spec(SPEC)
SPEC.loader.exec_module(MODULE)


def fixture():
	stacks = [dict.fromkeys(MODULE.STACK_FIELDS, 0) for _ in range(2)]
	for stack, capacity in zip(stacks, (8192, 16384)):
		stack.update(capacity=capacity, painted_words=capacity//4-16, peak=4096, samples=5, launches=1)
	heap = dict.fromkeys(MODULE.HEAP_FIELDS, 0)
	heap.update(capacity=17900, current=8192, peak=12288, requests=8, budget=17900, arena=8192,
		allocated=4096, allocated_peak=6144, free_bytes=4096, free_blocks=1, allocation_samples=5, try_requests=2)
	return {'version': 3, 'stack': stacks, 'heap': heap}, {'linker_ram': {'status': 'available', 'heap_address_span_bytes': 17900,
		'stacks': [{'core': 0, 'linker_reserved_bytes': 8192}, {'core': 1, 'linker_reserved_bytes': 16384}]}}


class RuntimeMemoryReportTest(unittest.TestCase):
	def test_observed(self):
		snapshot, elf = fixture()
		result = MODULE.report(snapshot, elf)
		self.assertEqual(result['status'], 'observed_no_error')
		self.assertEqual(result['stacks'][0]['observed_remaining_bytes'], 4096)
		self.assertEqual(result['heap']['observed_peak_bytes'], 12288)

	def test_missing(self):
		snapshot, elf = fixture()
		snapshot['stack'][1] = dict.fromkeys(MODULE.STACK_FIELDS, 0)
		snapshot['heap'] = dict.fromkeys(MODULE.HEAP_FIELDS, 0)
		result = MODULE.report(snapshot, elf)
		self.assertEqual(result['status'], 'incomplete')
		self.assertIsNone(result['stacks'][1]['observed_remaining_bytes'])
		self.assertEqual(len(result['missing']), 2)

	def test_errors(self):
		for key, value in [('invalid', 1), ('failed', 1), ('budget_rejected', 1), ('try_failed', 1),
			('allocation_invalid', 1), ('capacity', 17899), ('peak', 20000), ('current', 16000),
			('budget', 18000), ('budget', 10000), ('allocated', 9000), ('allocated_peak', 1), ('free_bytes', 5000)]:
			with self.subTest(key=key):
				snapshot, elf = fixture()
				snapshot['heap'][key] = value
				self.assertEqual(MODULE.report(snapshot, elf)['status'], 'observed_error')
		for key, value in [('invalid', 1), ('bottom_touched', 1), ('peak', 8193), ('painted_words', 2049), ('capacity', 4096)]:
			with self.subTest(key=key):
				snapshot, elf = fixture()
				snapshot['stack'][0][key] = value
				self.assertEqual(MODULE.report(snapshot, elf)['status'], 'observed_error')

	def test_inconsistent_capture(self):
		for fields in ({'painted_words': 2048}, {'painted_words': 1024, 'peak': 64},
			{'launches': 0}, {'peak': 8192}, {'peak': 4097}):
			with self.subTest(fields=fields):
				snapshot, elf = fixture()
				snapshot['stack'][0].update(fields)
				result = MODULE.report(snapshot, elf)
				self.assertEqual(result['status'], 'observed_error')
				self.assertIsNone(result['stacks'][0]['observed_remaining_bytes'])
		# 再launchで塗布範囲が変わっても、それ以前の最大値を維持できる。
		snapshot, elf = fixture()
		snapshot['stack'][0].update(painted_words=2032, peak=6000, launches=2)
		self.assertEqual(MODULE.report(snapshot, elf)['status'], 'observed_no_error')
		for fields in ({'arena': 14000}, {'allocated_peak': 13000}):
			with self.subTest(fields=fields):
				snapshot, elf = fixture()
				snapshot['heap'].update(fields)
				self.assertEqual(MODULE.report(snapshot, elf)['status'], 'observed_error')
		# 拡張未観測の状態は正常ではなく、計測不足とする。
		snapshot, elf = fixture()
		snapshot['heap'].update(capacity=0, current=0, peak=0, requests=0, budget=0)
		self.assertEqual(MODULE.report(snapshot, elf)['status'], 'incomplete')

	def test_schema(self):
		snapshot, elf = fixture()
		for value in (True, -1, 2**32, 1.0, '1'):
			bad = copy.deepcopy(snapshot)
			bad['stack'][0]['peak'] = value
			with self.assertRaises(ValueError):
				MODULE.report(bad, elf)
		for key, value in [('version', 2), ('stack', []), ('heap', {})]:
			with self.assertRaises(ValueError):
				MODULE.report(dict(snapshot, **{key: value}), elf)
		bad = copy.deepcopy(elf)
		bad['linker_ram']['heap_address_span_bytes'] = 0
		with self.assertRaises(ValueError):
			MODULE.report(snapshot, bad)
		elf['linker_ram']['stacks'][0]['linker_reserved_bytes'] = 2048
		with self.assertRaises(ValueError):
			MODULE.report(snapshot, elf)

	def test_capture_fields(self):
		# GDBを使わず、公開構造体の全フィールドと固定出力書式を照合する。
		header = (ROOT/'keycore/platform/rp2040/runtime_memory_metrics.h').read_text()
		for name, expected in [('keycore_stack_metrics_t', MODULE.STACK_FIELDS), ('keycore_heap_metrics_t', MODULE.HEAP_FIELDS)]:
			body = re.search(r'typedef struct \{([^{}]+)\} '+name+r';', header).group(1)
			self.assertEqual(re.findall(r'\w+', body.replace('uint32_t', '')), expected)
		snapshot, _ = fixture()
		output = ''
		for line in (ROOT/'scripts/runtime-memory-capture.gdb').read_text().splitlines():
			if not line.lstrip().startswith('printf '):
				continue
			fmt, args = re.fullmatch(r'\s*printf ("(?:[^"\\]|\\.)*"), (.*)', line).groups()
			values = []
			for expr in args.split(', '):
				if expr == 'keycore_runtime_memory.version':
					values.append(snapshot['version'])
				else:
					kind, index, name = re.fullmatch(r'keycore_runtime_memory\.(stack\[([01])\]|heap)\.(\w+)', expr).groups()
					values.append(snapshot['heap'][name] if kind == 'heap' else snapshot['stack'][int(index)][name])
			output += json.loads(fmt) % tuple(values)
		self.assertEqual(json.loads(output), snapshot)

	def test_cli(self):
		with tempfile.TemporaryDirectory() as directory:
			snapshot, elf = fixture()
			snap, layout = Path(directory)/'snapshot.json', Path(directory)/'elf-size.json'
			layout.write_text(json.dumps(elf))
			cmd = [sys.executable, str(ROOT/'scripts/runtime-memory-report.py'), str(snap), str(layout)]
			for expected in (0, 2, 1):
				snap.write_text(json.dumps(snapshot))
				result = subprocess.run(cmd, capture_output=True, text=True)
				self.assertEqual(result.returncode, expected, result.stderr)
				json.loads(result.stdout)
				if expected == 0:
					snapshot['stack'][1]['samples'] = 0
				else:
					snapshot['heap']['failed'] = 1
			snap.write_text('{"version":3,"version":3}')
			self.assertEqual(subprocess.run(cmd, capture_output=True).returncode, 3)


if __name__ == '__main__':
	unittest.main()

#!/usr/bin/env python3
"""Preflight a trusted Actions M4 compact-history artifact without writing to a device."""
import argparse
import hashlib
import importlib
import io
import json
from pathlib import Path
import re
import struct
import zipfile

LIMITS = {
	'pico_fido.uf2': 2 * 1024 * 1024,
	'firmware.elf': 32 * 1024 * 1024,
	'SHA256SUMS': 256,
	'keycore-commit.txt': 256,
	'history48-manifest.json': 4096,
	'size.json': 4096,
	'elf-size.json': 64 * 1024,
}
ZIP_LIMIT = 64 * 1024 * 1024


def sha256(data):
	return hashlib.sha256(data).hexdigest()


def verify(data, expected_sha, generation):
	"""Use the digest and generation commit from the trusted Actions run, not the ZIP."""
	if not re.fullmatch(r'[0-9a-f]{64}', expected_sha) or sha256(data) != expected_sha:
		raise ValueError('ZIP SHA-256 does not match the trusted Actions digest')
	if not re.fullmatch(r'[0-9a-f]{40}', generation):
		raise ValueError('Expected generation commit must be the full Git SHA')
	with zipfile.ZipFile(io.BytesIO(data)) as archive:
		entries = archive.infolist()
		names = [entry.filename for entry in entries]
		if len(set(names)) != len(names) or not LIMITS.keys() <= set(names):
			raise ValueError('ZIP has missing or duplicate members')
		members = {}
		for name, limit in LIMITS.items():
			entry = archive.getinfo(name)
			if not 0 < entry.file_size <= limit:
				raise ValueError(f'Invalid member size: {name}')
			with archive.open(entry) as stream:
				members[name] = stream.read(limit + 1)
			if len(members[name]) != entry.file_size:
				raise ValueError(f'Invalid member size: {name}')
	if members['keycore-commit.txt'].decode('ascii').strip() != generation:
		raise ValueError('Generation commit does not match the trusted Actions run')
	uf2, elf = members['pico_fido.uf2'], members['firmware.elf']
	uf2_sha = sha256(uf2)
	if members['SHA256SUMS'].decode('ascii').split() != [uf2_sha, 'pico_fido.uf2']:
		raise ValueError('UF2 SHA256SUMS does not match')
	blocks = importlib.import_module('reserve-keymap-flash').verify_history48_update(
		uf2, json.loads(members['history48-manifest.json']), compact=True)
	flash_size = importlib.import_module('firmware-size')
	flash = flash_size.measure(uf2, 'history48')
	elf_size = importlib.import_module('elf-size')
	ram = elf_size.measure(elf)
	elf_size.require_runtime_stacks(ram)
	elf_size.verify_history48_load_image(uf2, elf)
	for name, report in [('size.json', flash), ('elf-size.json', ram)]:
		if json.dumps(json.loads(members[name]), sort_keys=True) != json.dumps(report, sort_keys=True):
			raise ValueError(f'Resource report does not match recomputation: {name}')
	return {'generation': generation, 'zip_sha256': expected_sha, 'uf2_sha256': uf2_sha,
		'elf_sha256': sha256(elf), 'history48_blocks': blocks,
		'flash_span_bytes': flash['flash_span_bytes'], 'flash_budget_bytes': flash['budget_bytes'],
		'ram_allocated_bytes': ram['ram_allocated_section_bytes'], 'ram_capacity_bytes': ram['ram_capacity_bytes'],
		'core0_reserved_bytes': 8192, 'core1_reserved_bytes': 16384,
		'scope': 'Offline preflight only; not firmware authenticity, runtime high-water or hardware acceptance.'}


def main():
	parser = argparse.ArgumentParser(description=__doc__)
	parser.add_argument('zip', type=Path)
	parser.add_argument('--zip-sha256', required=True, help='64 hex digits from trusted Actions metadata')
	parser.add_argument('--generation', required=True, help='full generation commit from the trusted Actions run')
	args = parser.parse_args()
	try:
		with args.zip.open('rb') as stream:
			data = stream.read(ZIP_LIMIT + 1)
		if len(data) > ZIP_LIMIT:
			raise ValueError('ZIP exceeds the verifier size limit')
		print(json.dumps(verify(data, args.zip_sha256, args.generation), indent=2))
	except (OSError, ValueError, zipfile.BadZipFile, EOFError, RuntimeError, struct.error) as error:
		parser.exit(1, f'{error}\n')


if __name__ == '__main__':
	main()

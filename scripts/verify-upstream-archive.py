#!/usr/bin/env python3
"""固定版上流アーカイブをGitツリーSHAで検証する。"""
import argparse
import hashlib
import os
from pathlib import Path
import sys


def git_hash(kind, data):
	# Gitのオブジェクトヘッダーを含めてハッシュ化する。
	return hashlib.sha1(kind.encode() + b' ' + str(len(data)).encode() + b'\0' + data).digest()


def tree_hash(path, links=None, excluded=()):
	# gitlinkは内容ではなく固定コミットを記録し、別のツリーとして検証する。
	path = Path(path)
	links = links or {}
	if not path.is_dir() or path.is_symlink():
		raise ValueError(f'Not a source directory: {path}')

	def walk(directory):
		entries = []
		children = {p.name: p for p in directory.iterdir() if p.name != '.git'}
		for relative in links:
			p = path / relative
			if p.parent == directory:
				children.setdefault(p.name, p)
		for child in children.values():
			relative = child.relative_to(path).as_posix()
			if relative in excluded:
				continue
			is_directory = False
			if relative in links:
				mode, digest = b'160000', bytes.fromhex(links[relative])
			elif child.is_symlink():
				mode, digest = b'120000', git_hash('blob', os.fsencode(os.readlink(child)))
			elif child.is_dir():
				mode, digest, is_directory = b'40000', walk(child), True
				if digest == git_hash('tree', b''):
					continue
			elif child.is_file():
				mode = b'100755' if child.stat().st_mode & 0o111 else b'100644'
				digest = git_hash('blob', child.read_bytes())
			else:
				raise ValueError(f'Unsupported filesystem object: {child}')
			name = os.fsencode(child.name)
			entries.append((name + (b'/' if is_directory else b''), mode + b' ' + name + b'\0' + digest))
		return git_hash('tree', b''.join(value for _, value in sorted(entries)))

	return walk(path).hex()


def verify(fido, sdk, picotool):
	keys = fido / 'pico-keys-sdk'
	deps = keys / 'third-party'
	mbedtls = deps / 'mbedtls'
	sdk_links = {
		'lib/btstack': '501e6d2b86e6c92bfb9c390bcf55709938e25ac1',
		'lib/cyw43-driver': 'c1075d4bc440422cf2b2fd12c64a1f53f77660ee',
		'lib/lwip': '0a0452b2c39bdd91e252aef045c115f88f6ca773',
		'lib/mbedtls': '5a764e5555c64337ed17444410269ff21cb617b1',
		'lib/tinyusb': '86ad6e56c1700e85f1c5678607a762cfe3aa2f47',
	}
	# tree SHAは固定コミットのGitデータから確認した値とする。
	required = [
		('Pico Fido', fido, '0cd5b62844b05145f851dff0f6845f6c46c31c9d', {'pico-keys-sdk': '7c5f4d9b95d5c17531a45c74c673822242d4d376'}, ()),
		('Pico Keys SDK', keys, 'a543412d9d98d47242d7ebb451afd15881569614', {}, ('third-party/mbedtls', 'third-party/tinycbor')),
		('Mbed TLS', mbedtls, '3a13c7bc778b6cb79a839bab2dfe5b01883f32ca', {'framework': 'dde0c4a0e448a0552f18817dcea633bb851fd288'}, ('.picokeys_dep_source',)),
		('Mbed TLS framework', mbedtls / 'framework', '50e13842aeec74b4164df86fdfcfe4827aff6b13', {}, ()),
		('TinyCBOR', deps / 'tinycbor', 'a4720202b3cf8769b4d7cfaaacdcced89f19e2d4', {}, ('.picokeys_dep_source',)),
		('Pico SDK', sdk, '54bee77fbe25885f646ea83f5c16cb22f8e731f6', sdk_links, ()),
		('TinyUSB', sdk / 'lib/tinyusb', '5ec921cba2240a1001cf03bc7f40269bc3175ee7', {}, ()),
		('picotool', picotool, 'a74ce55bb6a3afd3c92833a77c46d69262e4564a', {}, ()),
	]
	optional = {
		'lib/btstack': '5763630390e1d5e0c658411a77af2d9fa95a0d33',
		'lib/cyw43-driver': 'e522dc9d6dbd39a582bfaf88503b355c03a5782e',
		'lib/lwip': 'f0a99ea87d92f63895a6d053e3185838ebecf2d0',
		'lib/mbedtls': 'c7511c1e25138b3d446e6bd4fbc9ae50f2e24949',
	}
	for name, digest in optional.items():
		p = sdk / name
		if p.is_dir() and any(p.iterdir()):
			required.append((name, p, digest, {}, ()))
		else:
			print(f'OMITTED: {name} (gitlink only; not an audited source tree)')
	for name, directory, expected, links, excluded in required:
		actual = tree_hash(directory, links, excluded)
		if actual != expected:
			raise ValueError(f'{name}: expected {expected}, got {actual}')
		print(f'PASS: {name} {actual}')


def main():
	parser = argparse.ArgumentParser(description=__doc__)
	parser.add_argument('--fido', type=Path, required=True)
	parser.add_argument('--sdk', type=Path, required=True)
	parser.add_argument('--picotool', type=Path, required=True)
	args = parser.parse_args()
	try:
		verify(args.fido, args.sdk, args.picotool)
	except (OSError, ValueError) as error:
		print(error, file=sys.stderr)
		return 1
	return 0


if __name__ == '__main__':
	sys.exit(main())

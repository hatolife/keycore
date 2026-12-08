#!/usr/bin/env python3
"""固定版の公式npm配布物から通信不要の単体復旧HTMLを再現可能に生成する。"""
import argparse
import base64
import hashlib
import html
from pathlib import Path
import re
import tarfile

VERSION = '6.3.3'
ARCHIVE_SHA256 = '6a782f9b5dc0b61ed533caf7cc8b1d42166daee0259b6697e8f1c60ad151de36'
SCRIPT_SHA256 = '5c2c44a97f16aee9ff1b7bfdc483b63a3139ad830d81ec5f61c1c0c0e5618ba5'
ROOT = Path(__file__).resolve().parents[1]


def digest(data):
	return hashlib.sha256(data).hexdigest()


def csp_hash(text):
	return "'sha256-" + base64.b64encode(hashlib.sha256(text.encode('utf-8')).digest()).decode('ascii') + "'"


def build(package):
	# アーカイブ全体と実行する配布JSを固定する。外部ライブラリの自動更新は行わない。
	if digest(package.read_bytes()) != ARCHIVE_SHA256:
		raise ValueError('unexpected OpenPGP.js package hash')
	with tarfile.open(package, 'r:gz') as archive:
		library = archive.extractfile('package/dist/openpgp.min.js').read()
		license_text = archive.extractfile('package/LICENSE').read().decode('utf-8')
	license_text = '\n\n'.join([(ROOT / 'LICENSE').read_text(encoding='utf-8'), license_text, (ROOT / 'LICENSES/GPL-3.0.txt').read_text(encoding='utf-8')])
	if digest(library) != SCRIPT_SHA256:
		raise ValueError('unexpected OpenPGP.js script hash')
	library = library.decode('utf-8').removesuffix('//# sourceMappingURL=openpgp.min.js.map\n')
	root = ROOT / 'configurator'
	scripts = [library] + [(root / name).read_text(encoding='utf-8') for name in ('kckm.js','kcix.js','backup_document.js','recovery_inventory.js','recovery_revocation.js','recovery_preview.js','recovery_crypto.js','recovery_page.js')]
	if any('</script' in script.lower() or '\r' in script for script in scripts):
		raise ValueError('unsafe inline script')
	template = (root / 'recovery_template.html').read_text(encoding='utf-8')
	style, = re.findall(r'<style>(.*?)</style>', template, re.S)
	csp = "default-src 'none'; script-src " + ' '.join(map(csp_hash,scripts)) + '; style-src ' + csp_hash(style) + "; connect-src 'none'; object-src 'none'; base-uri 'none'; form-action 'none'; worker-src 'none'"
	for marker in ('@CSP@','@LICENSE@','@SCRIPTS@'):
		if template.count(marker) != 1:
			raise ValueError('invalid recovery template')
	return template.replace('@CSP@',html.escape(csp,quote=True)).replace('@LICENSE@',html.escape(license_text)).replace('@SCRIPTS@','\n'.join('<script>'+script+'</script>' for script in scripts)).encode('utf-8')


def main():
	parser = argparse.ArgumentParser(description=__doc__)
	parser.add_argument('package',type=Path)
	parser.add_argument('output',type=Path)
	args = parser.parse_args()
	data = build(args.package)
	# 既存の配布物は上書きしない。
	with args.output.open('xb') as output:
		output.write(data)
	print(digest(data),args.output)


if __name__ == '__main__':
	main()

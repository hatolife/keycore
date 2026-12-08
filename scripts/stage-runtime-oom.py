#!/usr/bin/env python3
"""評価構成の固定上流ソースに限定した割当失敗対策を適用する。"""
import argparse
from pathlib import Path
import sys

PATCHES = {
	'src/fido/cbor_get_assertion.c': (
		('                asserted = true;\n                residentx = resident;',
		 '                uint8_t *new_datax = (uint8_t *)calloc(1, len);\n                if (!new_datax) {\n                    CBOR_ERROR(CTAP2_ERR_PROCESSING);\n                }\n                memcpy(new_datax, data, len);\n                asserted = true;\n                residentx = resident;'),
		('                datax = (uint8_t *) calloc(1, len);\n                memcpy(datax, data, len);',
		 '                if (datax) {\n                    mbedtls_platform_zeroize(datax, lenx);\n                    free(datax);\n                }\n                datax = new_datax;'),
	),
	'pico-keys-sdk/src/fs/file.c': (
		('                fdata = (uint8_t *) calloc(1, new_len);\n                if (tpos > ctxi.data) {',
		 '                fdata = (uint8_t *) calloc(1, new_len);\n                if (!fdata) {\n                    return PICOKEYS_ERR_MEMORY_FATAL;\n                }\n                if (tpos > ctxi.data) {'),
		('    uint8_t *fdata = (uint8_t *) calloc(1, ef_size);\n    memcpy(fdata, file_get_data(ef), ef_size);',
		 '    uint8_t *fdata = (uint8_t *) calloc(1, ef_size ? ef_size : 1);\n    if (!fdata) {\n        return PICOKEYS_ERR_MEMORY_FATAL;\n    }\n    if (ef_size) {\n        memcpy(fdata, file_get_data(ef), ef_size);\n    }'),
		('    fdata = (uint8_t *) realloc(fdata, ef_size + tlv_len_tag(fid & 0x1f, len + 2));\n    uint8_t *f = fdata + ef_size;',
		 '    size_t append_size = tlv_len_tag(fid & 0x1f, len + 2);\n    if (append_size > SIZE_MAX - ef_size) {\n        free(fdata);\n        return PICOKEYS_ERR_MEMORY_FATAL;\n    }\n    uint8_t *fdata_new = (uint8_t *)realloc(fdata, ef_size + append_size);\n    if (!fdata_new) {\n        free(fdata);\n        return PICOKEYS_ERR_MEMORY_FATAL;\n    }\n    fdata = fdata_new;\n    uint8_t *f = fdata + ef_size;'),
	),
}


def stage(root):
	# 全ての置換条件が成立するまで書き込まない。
	outputs = {}
	for name, replacements in PATCHES.items():
		path = root / name
		text = path.read_text(encoding='utf-8')
		for old, new in replacements:
			if text.count(old) != 1 or new in text:
				raise ValueError('Unexpected or already patched allocation site: ' + name)
			text = text.replace(old, new, 1)
		outputs[path] = text
	for path, text in outputs.items():
		path.write_text(text, encoding='utf-8')


def main():
	p = argparse.ArgumentParser(description=__doc__)
	p.add_argument('stage', type=Path)
	a = p.parse_args()
	try:
		stage(a.stage)
	except (OSError, ValueError) as e:
		print(e, file=sys.stderr)
		return 1
	return 0


if __name__ == '__main__':
	sys.exit(main())

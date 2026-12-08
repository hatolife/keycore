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
	'src/fido/credential.c': (
		('    uint8_t *copy_cred_id = (uint8_t *) calloc(1, cred_id_len);\n    if (!cred) {\n        CBOR_ERROR(CTAP2_ERR_INVALID_CREDENTIAL);\n    }\n    memset(cred, 0, sizeof(Credential));\n    memcpy(copy_cred_id, cred_id, cred_id_len);',
		 '    uint8_t *copy_cred_id = NULL;\n    if (!cred) {\n        CBOR_ERROR(CTAP2_ERR_INVALID_CREDENTIAL);\n    }\n    memset(cred, 0, sizeof(Credential));\n    if (!cred_id || !cred_id_len) {\n        CBOR_ERROR(CTAP2_ERR_INVALID_CREDENTIAL);\n    }\n    copy_cred_id = (uint8_t *)calloc(1, cred_id_len);\n    if (!copy_cred_id) {\n        CBOR_ERROR(CTAP2_ERR_PROCESSING);\n    }\n    memcpy(copy_cred_id, cred_id, cred_id_len);'),
		('    cred->id.present = true;\n    cred->id.data = (uint8_t *) calloc(1, cred_id_len);\n    memcpy(cred->id.data, cred_id, cred_id_len);',
		 '    cred->id.data = (uint8_t *) calloc(1, cred_id_len);\n    if (!cred->id.data) {\n        CBOR_ERROR(CTAP2_ERR_PROCESSING);\n    }\n    cred->id.present = true;\n    memcpy(cred->id.data, cred_id, cred_id_len);'),
		('err:\n    free(copy_cred_id);\n    if (error != CborNoError) {',
		 'err:\n    if (copy_cred_id) {\n        mbedtls_platform_zeroize(copy_cred_id, cred_id_len);\n        free(copy_cred_id);\n    }\n    if (error != CborNoError) {\n        credential_free(cred);'),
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


USB = 'pico-keys-sdk/src/usb/usb.c'
HID = 'pico-keys-sdk/src/usb/hid/hid.c'
USB_MASKS = {
	'    enabled_usb_itf = PHY_USB_ITF_HID;': (1, 1),
	'    enabled_usb_itf = PHY_USB_ITF_HID | PHY_USB_ITF_KB;': (2, 2),
	'    enabled_usb_itf = PHY_USB_ITF_HID | PHY_USB_ITF_KB | PHY_USB_ITF_LWIP;': (2, 3),
}
USB_TIMEOUT_INIT = '    if (timeout_counter == NULL) {\n        timeout_counter = (uint32_t *)calloc(ITF_TOTAL, sizeof(uint32_t));\n    }'
HID_INIT = '''    if (ITF_HID_TOTAL == 0) {
        return;
    }
    if (send_buffer_size == NULL) {
        send_buffer_size = (uint16_t *)calloc(ITF_HID_TOTAL, sizeof(uint16_t));
    }
    if (last_write_result == NULL) {
        last_write_result = (write_status_t *)calloc(ITF_HID_TOTAL, sizeof(write_status_t));
    }
    if (hid_rx == NULL) {
        hid_rx = (usb_buffer_t *)calloc(ITF_HID_TOTAL, sizeof(usb_buffer_t));
    }
    if (hid_tx == NULL) {
        hid_tx = (usb_buffer_t *)calloc(ITF_HID_TOTAL, sizeof(usb_buffer_t));
    }'''


def usb_patches(usb):
	# prepare-firmware.pyで固定した実際のインターフェース数を用いる。
	counts = [count for mask, count in USB_MASKS.items() for _ in range(usb.splitlines().count(mask))]
	if len(counts) != 1:
		raise ValueError('Unexpected fixed USB configuration')
	hid, total = counts[0]
	config = '    ITF_HID_CONFIG = ITF_HID_TOTAL++;'
	config_total = '    ITF_CONFIG = ITF_TOTAL++;'
	if usb.count(config) != usb.count(config_total) or usb.count(config) > 1:
		raise ValueError('Unexpected configuration HID count')
	if usb.count(config):
		if (hid, total) != (2, 2):
			raise ValueError('Configuration HID requires integrated non-NCM mode')
		hid += 1
		total += 1
	elif (hid, total) == (2, 2):
		raise ValueError('Missing configuration HID')
	return {
		USB: (
			('#include "picokeys.h"', '#include "picokeys.h"\n#include "pico/stdlib.h"'),
			('static uint32_t *timeout_counter = NULL;', f'static uint32_t timeout_counter[{total}];'),
			(USB_TIMEOUT_INIT, f'    if (ITF_TOTAL != {total}) {{ panic("KeyCore USB count mismatch"); }}'),
		),
		HID: (
			('#include "picokeys.h"', '#include "picokeys.h"\n#include "pico/stdlib.h"'),
			('static usb_buffer_t *hid_rx = NULL, *hid_tx = NULL;', f'static usb_buffer_t hid_rx[{hid}], hid_tx[{hid}];'),
			('static uint16_t *send_buffer_size = NULL;', f'static uint16_t send_buffer_size[{hid}];'),
			('static write_status_t *last_write_result = NULL;', f'static write_status_t last_write_result[{hid}];'),
			(HID_INIT, f'    if (ITF_HID_TOTAL != {hid}) {{ panic("KeyCore HID count mismatch"); }}'),
		),
	}


def stage(root):
	# 全ての置換条件が成立するまで書き込まない。
	outputs = {}
	for name, replacements in {**PATCHES, **usb_patches((root / USB).read_text(encoding='utf-8'))}.items():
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

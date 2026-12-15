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


# 認証結果の失敗伝播と所有権を検査する。
ERROR_PATCHES = {
	'src/fido/cbor_client_pin.c': (
		('int cbor_client_pin(const uint8_t *data, size_t len) {',
		 'int cbor_client_pin(const uint8_t *data, size_t len) {\n    uint8_t *minpin_update = NULL;\n    size_t minpin_update_len = 0;'),
		('        // New PIN is valid and verified\n',
		 '        // New PIN is valid and verified\n        if (file_has_data(ef_minpin)) {\n            size_t size = file_get_size(ef_minpin);\n            if (size < 2 || size > 2 + MAX_RPIDS_MINPIN_LENGTH * RP_ID_HASH_LEN) {\n                CBOR_ERROR(CTAP2_ERR_PROCESSING);\n            }\n            if (file_get_data(ef_minpin)[1] == 1) {\n                minpin_update = (uint8_t *)calloc(1, size);\n                if (!minpin_update) { CBOR_ERROR(CTAP2_ERR_PROCESSING); }\n                minpin_update_len = size;\n                memcpy(minpin_update, file_get_data(ef_minpin), size);\n                minpin_update[1] = 0;\n            }\n        }\n'),
		('        if (file_has_data(ef_minpin) && file_get_data(ef_minpin)[1] == 1) {\n            uint8_t *tmpf = (uint8_t *) calloc(1, file_get_size(ef_minpin));\n            memcpy(tmpf, file_get_data(ef_minpin), file_get_size(ef_minpin));\n            tmpf[1] = 0;\n            file_put_data(ef_minpin, CONST_BYTE_ARRAY(tmpf, file_get_size(ef_minpin)));\n            free(tmpf);\n        }',
		 '        if (minpin_update) {\n            file_put_data(ef_minpin, CONST_BYTE_ARRAY(minpin_update, minpin_update_len));\n        }'),
		('err:\n    CBOR_FREE_BYTE_STRING(pinUvAuthParam);',
		 'err:\n    free(minpin_update);\n    CBOR_FREE_BYTE_STRING(pinUvAuthParam);'),
	),
	'src/fido/cbor.c': (
		('        apdu.sw = (uint16_t)cbor_parse(cmd, data, len);',
		 '        int status = cbor_parse(cmd, data, len);\n        if (status == CborErrorOutOfMemory || (cmd == CTAPHID_CBOR && (status < 0 || status > UINT8_MAX))) {\n            status = CTAP2_ERR_PROCESSING;\n        }\n        apdu.sw = (uint16_t)status;'),
	),
	'src/fido/credential.h': (
		('extern int credential_load(const uint8_t *cred_id, size_t cred_id_len, const uint8_t *rp_id_hash, Credential *cred);',
		 'extern int credential_load(const uint8_t *cred_id, size_t cred_id_len, const uint8_t *rp_id_hash, Credential *cred);\nextern bool keycore_credential_memory_error(int error);\nextern int keycore_credential_resident_match_id(const file_t *ef, const uint8_t *resident_id, size_t resident_id_len, bool *matched);'),
	),
	'src/fido/credential.c': (
		('int credential_load(const uint8_t *cred_id, size_t cred_id_len, const uint8_t *rp_id_hash, Credential *cred) {',
		 'bool keycore_credential_memory_error(int error) {\n    return error == CTAP2_ERR_PROCESSING || error == CborErrorOutOfMemory || error == PICOKEYS_ERR_NO_MEMORY || error == PICOKEYS_ERR_MEMORY_FATAL;\n}\n\nint credential_load(const uint8_t *cred_id, size_t cred_id_len, const uint8_t *rp_id_hash, Credential *cred) {'),
		('        if (!credential_resident_matches_rp(ef, rp_id_hash)) {\n            continue;\n        }\n        ret = credential_load_resident(ef, rp_id_hash, &rcred);\n        if (ret != 0) {\n            credential_free(&rcred);\n            continue;\n        }',
		 '        uint8_t stored_hash[RP_ID_HASH_LEN];\n        ret = credential_resident_rp_id_hash(ef, stored_hash);\n        if (ret != PICOKEYS_OK) {\n            credential_free(&cred);\n            return ret;\n        }\n        if (mbedtls_ct_memcmp(stored_hash, rp_id_hash, sizeof(stored_hash)) != 0) {\n            continue;\n        }\n        ret = credential_load_resident(ef, rp_id_hash, &rcred);\n        if (ret != 0) {\n            credential_free(&rcred);\n            if (keycore_credential_memory_error(ret)) {\n                credential_free(&cred);\n                return ret;\n            }\n            continue;\n        }'),
		('bool credential_resident_matches_id(const file_t *ef, const uint8_t *resident_id, size_t resident_id_len) {\n    if (!file_has_data(ef) || !resident_id || resident_id_len != CRED_RESIDENT_LEN) {\n        return false;\n    }\n    fido_resident_metadata_t imported_metadata;\n    if (resident_container_read_metadata((uint8_t)ef->fid, &imported_metadata) == PICOKEYS_OK && imported_metadata.properties == FIDO_RESIDENT_PROPERTY_IMPORTED) {\n        uint8_t *imported_resident_id = NULL;\n        size_t imported_resident_id_len = 0;\n        if (credential_resident_container_read_alloc(ef, FIDO_RESIDENT_OBJECT_CLIENT_ID, &imported_resident_id, &imported_resident_id_len) != PICOKEYS_OK) {\n            return false;\n        }\n        bool matches = imported_resident_id_len == resident_id_len && mbedtls_ct_memcmp(imported_resident_id, resident_id, resident_id_len) == 0;\n        free(imported_resident_id);\n        return matches;\n    }\n    uint8_t stored_id[CRED_RESIDENT_LEN];\n    if (resident_container_is_marker(ef)) {\n        uint8_t *client_record = NULL;\n        size_t client_record_len = 0;\n        if (credential_resident_container_read_alloc(ef, FIDO_RESIDENT_OBJECT_CLIENT_ID, &client_record, &client_record_len) != PICOKEYS_OK || client_record_len < sizeof(stored_id)) {\n            free(client_record);\n            return false;\n        }\n        memcpy(stored_id, client_record, sizeof(stored_id));\n        free(client_record);\n    }\n    else if (file_get_size(ef) >= RP_ID_HASH_LEN + CRED_RESIDENT_LEN && credential_is_resident(file_get_data(ef) + RP_ID_HASH_LEN, file_get_size(ef) - RP_ID_HASH_LEN)) {\n        memcpy(stored_id, file_get_data(ef) + RP_ID_HASH_LEN, sizeof(stored_id));\n    }\n    else if (file_get_size(ef) > RP_ID_HASH_LEN) {\n        if (credential_derive_resident(file_get_data(ef) + RP_ID_HASH_LEN, file_get_size(ef) - RP_ID_HASH_LEN, stored_id) != 0) {\n            return false;\n        }\n    }\n    else {\n        return false;\n    }\n    return mbedtls_ct_memcmp(stored_id, resident_id, sizeof(stored_id)) == 0;\n}\n',
		 'int keycore_credential_resident_match_id(const file_t *ef, const uint8_t *resident_id, size_t resident_id_len, bool *matched) {\n    if (!matched) {\n        return PICOKEYS_ERR_NULL_PARAM;\n    }\n    *matched = false;\n    if (!file_has_data(ef) || !resident_id || resident_id_len != CRED_RESIDENT_LEN) {\n        return PICOKEYS_OK;\n    }\n    uint8_t stored_id[CRED_RESIDENT_RECORD_LEN] = {0};\n    if (resident_container_is_marker(ef)) {\n        fido_resident_metadata_t metadata;\n        int ret = resident_container_read_metadata((uint8_t)ef->fid, &metadata);\n        if (ret != PICOKEYS_OK) {\n            return ret;\n        }\n        byte_buffer_t output = BYTE_BUFFER(stored_id, sizeof(stored_id));\n        ret = resident_container_read((uint8_t)ef->fid, FIDO_RESIDENT_OBJECT_CLIENT_ID, &output);\n        if (ret != PICOKEYS_OK) {\n            return ret;\n        }\n        if (output.len < CRED_RESIDENT_LEN || (metadata.properties == FIDO_RESIDENT_PROPERTY_IMPORTED && output.len != CRED_RESIDENT_LEN)) {\n            return PICOKEYS_WRONG_LENGTH;\n        }\n    }\n    else if (file_get_size(ef) >= RP_ID_HASH_LEN + CRED_RESIDENT_LEN && credential_is_resident(file_get_data(ef) + RP_ID_HASH_LEN, file_get_size(ef) - RP_ID_HASH_LEN)) {\n        memcpy(stored_id, file_get_data(ef) + RP_ID_HASH_LEN, CRED_RESIDENT_LEN);\n    }\n    else if (file_get_size(ef) > RP_ID_HASH_LEN) {\n        int ret = credential_derive_resident(file_get_data(ef) + RP_ID_HASH_LEN, file_get_size(ef) - RP_ID_HASH_LEN, stored_id);\n        if (ret != 0) {\n            return ret;\n        }\n    }\n    else {\n        return PICOKEYS_WRONG_LENGTH;\n    }\n    *matched = mbedtls_ct_memcmp(stored_id, resident_id, CRED_RESIDENT_LEN) == 0;\n    return PICOKEYS_OK;\n}\n\nbool credential_resident_matches_id(const file_t *ef, const uint8_t *resident_id, size_t resident_id_len) {\n    bool matched = false;\n    return keycore_credential_resident_match_id(ef, resident_id, resident_id_len, &matched) == PICOKEYS_OK && matched;\n}\n'),
	),
	'src/fido/cbor_make_credential.c': (
		('                if (!file_has_data(ef_cred) || !credential_resident_matches_rp(ef_cred, rp_id_hash)) {\n                    continue;\n                }\n                if (credential_resident_matches_id(ef_cred, excludeList[e].id.data, excludeList[e].id.len)) {\n                    if (credential_load_resident(ef_cred, rp_id_hash, &ecred) == 0 && (ecred.extensions.credProtect != CRED_PROT_UV_REQUIRED || (flags & FIDO2_AUT_FLAG_UV))) {',
		 '                if (!file_has_data(ef_cred)) {\n                    continue;\n                }\n                uint8_t stored_hash[RP_ID_HASH_LEN];\n                if (credential_resident_rp_id_hash(ef_cred, stored_hash) != PICOKEYS_OK) {\n                    credential_free(&ecred);\n                    CBOR_ERROR(CTAP2_ERR_PROCESSING);\n                }\n                if (memcmp(stored_hash, rp_id_hash, sizeof(stored_hash)) != 0) {\n                    continue;\n                }\n                bool matched = false;\n                if (keycore_credential_resident_match_id(ef_cred, excludeList[e].id.data, excludeList[e].id.len, &matched) != PICOKEYS_OK) {\n                    credential_free(&ecred);\n                    CBOR_ERROR(CTAP2_ERR_PROCESSING);\n                }\n                if (matched) {\n                    int load_ret = credential_load_resident(ef_cred, rp_id_hash, &ecred);\n                    if (load_ret != 0) {\n                        credential_free(&ecred);\n                        CBOR_ERROR(CTAP2_ERR_PROCESSING);\n                    }\n                    if (ecred.extensions.credProtect != CRED_PROT_UV_REQUIRED || (flags & FIDO2_AUT_FLAG_UV)) {'),
		('            if (credential_load(excludeList[e].id.data, excludeList[e].id.len, rp_id_hash, &ecred) == 0 && (ecred.extensions.credProtect != CRED_PROT_UV_REQUIRED || (flags & FIDO2_AUT_FLAG_UV))) {',
		 '            int load_ret = credential_load(excludeList[e].id.data, excludeList[e].id.len, rp_id_hash, &ecred);\n            if (keycore_credential_memory_error(load_ret)) {\n                credential_free(&ecred);\n                CBOR_ERROR(CTAP2_ERR_PROCESSING);\n            }\n            if (load_ret == 0 && (ecred.extensions.credProtect != CRED_PROT_UV_REQUIRED || (flags & FIDO2_AUT_FLAG_UV))) {'),
	),
	'src/fido/cbor_get_assertion.c': (
		('                            if (credential_load_resident(ef, rp_id_hash, &creds[creds_len]) != 0) {\n                                // Should never happen\n                                credential_free(&creds[creds_len]);\n                                continue;\n                            }',
		 '                            int load_ret = credential_load_resident(ef, rp_id_hash, &creds[creds_len]);\n                            if (load_ret != 0) {\n                                credential_free(&creds[creds_len]);\n                                if (keycore_credential_memory_error(load_ret)) {\n                                    CBOR_ERROR(CTAP2_ERR_PROCESSING);\n                                }\n                                continue;\n                            }'),
		('                    if (credential_load(allowList[e].id.data, allowList[e].id.len, rp_id_hash, &creds[creds_len]) != 0) {\n                        credential_free(&creds[creds_len]);\n                    }',
		 '                    int load_ret = credential_load(allowList[e].id.data, allowList[e].id.len, rp_id_hash, &creds[creds_len]);\n                    if (load_ret != 0) {\n                        credential_free(&creds[creds_len]);\n                        if (keycore_credential_memory_error(load_ret)) {\n                            CBOR_ERROR(CTAP2_ERR_PROCESSING);\n                        }\n                    }'),
		('                int ret = credential_load_resident(ef, rp_id_hash, &creds[creds_len]);\n                if (ret != 0) {\n                    credential_free(&creds[creds_len]);\n                }',
		 '                int ret = credential_load_resident(ef, rp_id_hash, &creds[creds_len]);\n                if (ret != 0) {\n                    credential_free(&creds[creds_len]);\n                    if (keycore_credential_memory_error(ret)) {\n                        CBOR_ERROR(CTAP2_ERR_PROCESSING);\n                    }\n                }'),
		('\n                            creds[numberOfCredentials++] = creds[i];\n',
		 '\n                            creds[numberOfCredentials++] = creds[i];\n                            memset(&creds[i], 0, sizeof(creds[i]));\n'),
		('\n                        creds[numberOfCredentials++] = creds[i];\n',
		 '\n                        creds[numberOfCredentials++] = creds[i];\n                        memset(&creds[i], 0, sizeof(creds[i]));\n'),
	),
	'src/fido/cmd_authenticate.c': (
		('    uint8_t *tmp_kh = (uint8_t *) calloc(1, req->keyHandleLen);\n    memcpy(tmp_kh, req->keyHandle, req->keyHandleLen);',
		 '    uint8_t *tmp_kh = (uint8_t *) calloc(1, req->keyHandleLen);\n    if (!tmp_kh) {\n        mbedtls_ecp_keypair_free(&key);\n        return SW_EXEC_ERROR();\n    }\n    memcpy(tmp_kh, req->keyHandle, req->keyHandleLen);'),
	),
	'src/fido/cbor_config.c': (
		('    uint8_t *verify_payload = (uint8_t *) calloc(1, 32 + 1 + 1 + raw_subpara_len);\n    memset(verify_payload, 0xff, 32);',
		 '    if (raw_subpara_len > UINT16_MAX - 34u) {\n        CBOR_ERROR(CTAP1_ERR_INVALID_LEN);\n    }\n    uint8_t *verify_payload = (uint8_t *) calloc(1, 32 + 1 + 1 + raw_subpara_len);\n    if (!verify_payload) {\n        CBOR_ERROR(CTAP2_ERR_PROCESSING);\n    }\n    memset(verify_payload, 0xff, 32);'),
		('                uint8_t *val = calloc(1, 2 + vendorParamByteString.len);\n                if (val) {',
		 '                if (vendorParamByteString.len > SIZE_MAX - 2u) {\n                    CBOR_ERROR(CTAP2_ERR_PROCESSING);\n                }\n                uint8_t *val = calloc(1, 2 + vendorParamByteString.len);\n                if (!val) {\n                    CBOR_ERROR(CTAP2_ERR_PROCESSING);\n                }\n                {'),
		('        if (forceChangePin) {\n            resetPersistentPinUvAuthToken();\n            resetPinUvAuthToken();\n        }\n        uint8_t *dataf = (uint8_t *) calloc(1, 2 + minPinLengthRPIDs_len * RP_ID_HASH_LEN);',
		 '        uint8_t *dataf = (uint8_t *) calloc(1, 2 + minPinLengthRPIDs_len * RP_ID_HASH_LEN);\n        if (!dataf) {\n            CBOR_ERROR(CTAP2_ERR_PROCESSING);\n        }\n        if (forceChangePin) {\n            resetPersistentPinUvAuthToken();\n            resetPinUvAuthToken();\n        }'),
	),
}
for _name, _replacements in ERROR_PATCHES.items():
	PATCHES[_name] = PATCHES.get(_name, ()) + _replacements


# 乱数隔離評価側はトークン再生成の戻り値も検査する。その検査を維持して確保順だけを変更する。
ENTROPY_CONFIG_RESET = (
	'            resetPersistentPinUvAuthToken();\n            resetPinUvAuthToken();',
	'            if (resetPersistentPinUvAuthToken() != 0 || resetPinUvAuthToken() != 0) { CBOR_ERROR(CTAP2_ERR_PROCESSING); }',
	'            if (resetPersistentPinUvAuthToken() != 0 || resetPinUvAuthToken() != 0) { free(dataf); CBOR_ERROR(CTAP2_ERR_PROCESSING); }',
)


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


# 直接の確保失敗を検証済みの呼出しに限定する。SDK全体のpanicを無効にしない。
RECOVERABLE_CALLOC = {
	'src/fido/cbor_make_credential.c': ('    aut_data = (uint8_t *) calloc(1, aut_data_size);',),
	'src/fido/cbor_get_assertion.c': ('                uint8_t *new_datax = (uint8_t *)calloc(1, len);', '    aut_data = (uint8_t *) calloc(1, aut_data_size);'),
	'src/fido/credential.c': ('    copy_cred_id = (uint8_t *)calloc(1, cred_id_len);', '    cred->id.data = (uint8_t *) calloc(1, cred_id_len);'),
	'src/fido/cmd_authenticate.c': ('    uint8_t *tmp_kh = (uint8_t *) calloc(1, req->keyHandleLen);',),
	'src/fido/cbor_config.c': ('    uint8_t *verify_payload = (uint8_t *) calloc(1, 32 + 1 + 1 + raw_subpara_len);', '        uint8_t *dataf = (uint8_t *) calloc(1, 2 + minPinLengthRPIDs_len * RP_ID_HASH_LEN);'),
	'src/fido/cbor_client_pin.c': ('                minpin_update = (uint8_t *)calloc(1, size);',),
}


def bind_recoverable(root, outputs):
	for name, allocations in RECOVERABLE_CALLOC.items():
		path = root / name
		text = outputs.get(path)
		if text is None:
			text = path.read_text(encoding='utf-8')
		include = '#include "picokeys.h"'
		if text.count(include) != 1 or 'keycore_runtime_try_calloc' in text:
			raise ValueError('Unexpected recoverable allocation declaration: '+name)
		text = text.replace(include, include+'\n#include <stddef.h>\nextern void* keycore_runtime_try_calloc(size_t count,size_t size);', 1)
		for old in allocations:
			if text.count(old) != 1:
				raise ValueError('Unexpected recoverable allocation site: '+name)
			text = text.replace(old, old.replace('calloc(', 'keycore_runtime_try_calloc('), 1)
		outputs[path] = text


def stage(root, static_usb=True, recoverable=False):
	# 全ての置換条件が成立するまで書き込まない。
	outputs = {}
	patches = dict(PATCHES)
	if static_usb:
		patches.update(usb_patches((root / USB).read_text(encoding='utf-8')))
	for name, replacements in patches.items():
		path = root / name
		text = path.read_text(encoding='utf-8')
		for old, new in replacements:
			if name == 'src/fido/cbor_config.c' and ENTROPY_CONFIG_RESET[0] in old:
				alternate = old.replace(ENTROPY_CONFIG_RESET[0], ENTROPY_CONFIG_RESET[1])
				if text.count(alternate) == 1 and text.count(old) == 0:
					old, new = alternate, new.replace(ENTROPY_CONFIG_RESET[0], ENTROPY_CONFIG_RESET[2])
			if text.count(old) != 1 or new in text:
				raise ValueError('Unexpected or already patched allocation site: ' + name)
			text = text.replace(old, new, 1)
		outputs[path] = text
	if recoverable:
		if not static_usb:
			raise ValueError('Firmware allocation recovery requires static USB')
		bind_recoverable(root, outputs)
	for path, text in outputs.items():
		path.write_text(text, encoding='utf-8')


def main():
	p = argparse.ArgumentParser(description=__doc__)
	p.add_argument('stage', type=Path)
	p.add_argument('--host', action='store_true', help='Local emulator only; retain host USB allocation')
	p.add_argument('--recoverable', action='store_true', help='Use guarded firmware allocations with the independent-stack linker')
	a = p.parse_args()
	try:
		stage(a.stage, static_usb=not a.host, recoverable=a.recoverable)
	except (OSError, ValueError) as e:
		print(e, file=sys.stderr)
		return 1
	return 0


if __name__ == '__main__':
	sys.exit(main())

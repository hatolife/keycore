#include "manager_cm_native.h"
#if defined(KEYCORE_NATIVE_CM_EXPERIMENT) && KEYCORE_NATIVE_CM_EXPERIMENT
#include "credential.h"
#include "object_crypto_provider.h"
#include "crypto_utils.h"
#include "mbedtls/platform_util.h"
static int cm_root_load(void *ctx, uint8_t root[32]) {
    memcpy(root, ctx, 32);
    return PICOKEYS_OK;
}
static int cm_public_root_load(void *ctx, uint8_t root[32]) {
    (void)ctx;
    derive_kbase(root);
    return PICOKEYS_OK;
}
static bool cm_identity_valid(void *ctx, const file_object_record_identity_t *identity) {
    (void)ctx;
    return identity->key_domain == 0;
}
/* 取得済みmanifestの指定レコードだけを開く。旧世代への個別フォールバックはしない。 */
static int cm_read_object(uint8_t slot, const file_object_container_state_t *state, uint16_t type, byte_buffer_t *out) {
    const file_object_manifest_t *manifest = &state->candidates[state->current_slot].manifest;
    const file_object_descriptor_t *object = file_object_container_find(manifest, type, 0);
    uint16_t fid = 0;
    uint8_t policy[FILE_OBJECT_POLICY_HASH_SIZE];
    if (!object || object->logical_size > out->capacity || resident_layout_record_fid(NULL, slot, object, &fid) != PICOKEYS_OK || resident_policy_hash(NULL, object->policy_id, policy) != PICOKEYS_OK) {
        return PICOKEYS_WRONG_DATA;
    }
    file_t *record = file_search(fid);
    if (!file_has_data(record)) {
        return PICOKEYS_ERR_FILE_NOT_FOUND;
    }
    file_object_manifest_t single = *manifest;
    single.object_count = 1;
    single.has_object = true;
    single.object = *object;
    int ret = file_object_record_unseal(&single, policy, state->crypto.protector, CONST_BYTE_ARRAY(file_get_data(record), file_get_size(record)), out);
    return ret == PICOKEYS_OK && out->len != object->logical_size ? PICOKEYS_WRONG_DATA : ret;
}
/* 現用nativeコンテナの表示情報を独立CM鍵で読む。秘密鍵オブジェクトは読み出さない。 */
int keycore_cm_read_slot(const uint8_t wrapping[32], uint8_t slot, keycore_cm_native_row *row) {
    if (!row) {
        return PICOKEYS_ERR_NULL_PARAM;
    }
    mbedtls_platform_zeroize(row, sizeof(*row));
    if (!resident_container_is_marker(file_search((uint16_t)(EF_CRED + slot)))) {
        return PICOKEYS_ERR_FILE_NOT_FOUND;
    }
    uint8_t root[32] = {0}, rp_hash[32] = {0}, client[CRED_RESIDENT_RECORD_LEN] = {0}, envelope[MAX_CRED_ID_LENGTH] = {0}, meta[FIDO_RESIDENT_METADATA_SIZE] = {0};
    file_object_crypto_provider_t provider = {0};
    int ret = keycore_cm_load_root(wrapping, root);
    if (ret != PICOKEYS_OK) {
        goto done;
    }
    const file_object_crypto_provider_config_t config = { .ctx = root, .namespace_id = FIDO_OBJECT_NAMESPACE, .load_root = cm_root_load, .load_public_root = cm_public_root_load, .identity_valid = cm_identity_valid };
    ret = file_object_crypto_provider_init(&provider, &config);
    if (ret != PICOKEYS_OK) {
        goto done;
    }
    const file_object_container_crypto_t crypto = { .auth = file_object_crypto_manifest_authenticator(&provider), .protector = file_object_crypto_record_protector(&provider) };
    file_object_container_state_t state;
    ret = file_object_container_load(&resident_container_layout, slot, &crypto, NULL, &state);
    if (ret != PICOKEYS_OK) {
        goto done;
    }
    ret = PICOKEYS_WRONG_DATA;
    for (uint8_t bank = 0; bank < FILE_OBJECT_CONTAINER_SLOT_COUNT; ++bank) {
        if (file_has_data(file_search(resident_manifest_fid(slot, bank))) && !state.candidates[bank].valid) {
            goto done;
        }
    }
    byte_buffer_t rp_out = BYTE_BUFFER(rp_hash, sizeof(rp_hash)), id_out = BYTE_BUFFER(client, sizeof(client)), meta_out = BYTE_BUFFER(meta, sizeof(meta)), env_out = BYTE_BUFFER(envelope, sizeof(envelope));
    if (cm_read_object(slot, &state, FIDO_RESIDENT_OBJECT_RP_ID_HASH, &rp_out) != PICOKEYS_OK || rp_out.len != sizeof(rp_hash) ||
        cm_read_object(slot, &state, FIDO_RESIDENT_OBJECT_CLIENT_ID, &id_out) != PICOKEYS_OK || id_out.len != sizeof(client) ||
        cm_read_object(slot, &state, FIDO_RESIDENT_OBJECT_STATE, &meta_out) != PICOKEYS_OK || meta_out.len != sizeof(meta) ||
        meta[0] != FIDO_RESIDENT_STATUS_ACTIVE || meta[1] != FIDO_RESIDENT_PROPERTY_NATIVE || get_uint32_be(meta + 2) != 0 ||
        !credential_resident_id_uses_stable_keys(client, CRED_RESIDENT_LEN) || client[CRED_RESIDENT_SILENT_VERSION_OFFSET] != CRED_RESIDENT_SILENT_VERSION ||
        cm_read_object(slot, &state, FIDO_RESIDENT_OBJECT_CREDENTIAL, &env_out) != PICOKEYS_OK ||
        keycore_cm_decode_native(root, rp_hash, envelope, env_out.len, row) != PICOKEYS_OK) {
        goto done;
    }
    row->credential_len = CRED_RESIDENT_LEN;
    memcpy(row->credential, client, row->credential_len);
    row->generation = state.candidates[state.current_slot].manifest.generation;
    ret = PICOKEYS_OK;
done:
    file_object_crypto_provider_deinit(&provider);
    mbedtls_platform_zeroize(root, sizeof(root));
    mbedtls_platform_zeroize(client, sizeof(client));
    mbedtls_platform_zeroize(envelope, sizeof(envelope));
    mbedtls_platform_zeroize(meta, sizeof(meta));
    mbedtls_platform_zeroize(rp_hash, sizeof(rp_hash));
    if (ret != PICOKEYS_OK) {
        mbedtls_platform_zeroize(row, sizeof(*row));
    }
    return ret;
}
#endif

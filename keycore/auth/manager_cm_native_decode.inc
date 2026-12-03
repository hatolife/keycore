#include "manager_cm_native.h"
#if defined(KEYCORE_NATIVE_CM_EXPERIMENT) && KEYCORE_NATIVE_CM_EXPERIMENT
/* 標準の現用エンベロープ形式だけを扱い、復号後のCBORは既存パーサーで読む。 */
int keycore_cm_decode_native(const uint8_t root[32], const uint8_t rp_hash[32], uint8_t *envelope, size_t size, keycore_cm_native_row *row) {
    if (!root || !rp_hash || !envelope || !row || size <= CRED_SILENT_ENVELOPE_OVERHEAD || size > MAX_CRED_ID_LENGTH || memcmp(envelope, CRED_PROTO_25_S, CRED_PROTO_LEN) != 0) {
        return PICOKEYS_WRONG_DATA;
    }
    uint8_t key[32] = {0}, next[32] = {0}, actual_hash[32] = {0};
    Credential cred = {0};
    int ret = PICOKEYS_WRONG_DATA;
    const mbedtls_md_info_t *md = mbedtls_md_info_from_type(MBEDTLS_MD_SHA256);
    size_t length = size - CRED_SILENT_ENVELOPE_OVERHEAD;
    uint8_t *cipher = envelope + CRED_CIPHERTEXT_OFFSET;
    if (!md || mbedtls_md_hmac(md, root, 32, (const uint8_t *)"SLIP-0022", 9, key) != 0 ||
        mbedtls_md_hmac(md, key, 32, envelope, CRED_PROTO_LEN, next) != 0 ||
        mbedtls_md_hmac(md, next, 32, (const uint8_t *)"Encryption key", 14, key) != 0) {
        goto done;
    }
    mbedtls_chachapoly_context ctx;
    mbedtls_chachapoly_init(&ctx);
    int crypto = mbedtls_chachapoly_setkey(&ctx, key);
    if (crypto == 0) {
        crypto = mbedtls_chachapoly_auth_decrypt(&ctx, length, envelope + CRED_PROTO_LEN, rp_hash, RP_ID_HASH_LEN, cipher + length, cipher, cipher);
    }
    mbedtls_chachapoly_free(&ctx);
    if (crypto != 0 || credential_parse_metadata(cipher, length, &cred) != PICOKEYS_OK) {
        goto done;
    }
    if (!cred.rpId.present || !cred.rpId.data || !cred.rpId.len || cred.rpId.len > sizeof(row->rp) ||
        !cred.userId.present || !cred.userId.data || !cred.userId.len || cred.userId.len > sizeof(row->user) ||
        cred.userName.len > sizeof(row->account) || cred.userDisplayName.len > sizeof(row->name) ||
        (cred.userName.len && !cred.userName.data) || (cred.userDisplayName.len && !cred.userDisplayName.data) ||
        !cred.rpIdHash.present || !cred.rpIdHash.data || cred.rpIdHash.len != 32 ||
        mbedtls_sha256((const uint8_t *)cred.rpId.data, cred.rpId.len, actual_hash, 0) != 0 ||
        mbedtls_ct_memcmp(actual_hash, rp_hash, 32) != 0 || mbedtls_ct_memcmp(cred.rpIdHash.data, rp_hash, 32) != 0) {
        goto done;
    }
    row->rp_len = (uint16_t)cred.rpId.len;
    row->user_len = (uint16_t)cred.userId.len;
    row->account_len = (uint16_t)cred.userName.len;
    row->name_len = (uint16_t)cred.userDisplayName.len;
    memcpy(row->rp, cred.rpId.data, row->rp_len);
    memcpy(row->user, cred.userId.data, row->user_len);
    if (row->account_len) {
        memcpy(row->account, cred.userName.data, row->account_len);
    }
    if (row->name_len) {
        memcpy(row->name, cred.userDisplayName.data, row->name_len);
    }
    ret = PICOKEYS_OK;
done:
    if (cred.extensions.credBlob.data && !cred.extensions.credBlob.nofree) {
        mbedtls_platform_zeroize(cred.extensions.credBlob.data, cred.extensions.credBlob.len);
    }
    credential_free(&cred);
    mbedtls_platform_zeroize(key, sizeof(key));
    mbedtls_platform_zeroize(next, sizeof(next));
    mbedtls_platform_zeroize(actual_hash, sizeof(actual_hash));
    return ret;
}
#endif

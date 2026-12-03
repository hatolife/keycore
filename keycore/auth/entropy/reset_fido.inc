// 固定上流のfido.cからだけ取り込む。消去前に新規認証器の乱数依存データを準備する。
#if defined(PICO_PLATFORM)
#include "pico/multicore.h"
#endif

typedef struct {
	uint8_t key[33], cert[2048], auth[32], persistent_auth[32], state[32];
	size_t cert_len;
} keycore_reset_material_t;

static int keycore_prepare_reset_material(keycore_reset_material_t *m){
	if(keycore_rng_reseed()!=0){ return PICOKEYS_EXEC_ERROR; }
	mbedtls_ecdsa_context ecdsa;
	mbedtls_ecdsa_init(&ecdsa);
	int ret=mbedtls_ecdsa_genkey(&ecdsa,MBEDTLS_ECP_DP_SECP256R1,random_fill_iterator,NULL);
	if(ret==0){
		size_t size=0;
		ret=mbedtls_ecp_write_key_ext(&ecdsa,&size,m->key+1,sizeof(m->key)-1);
		if(ret==0 && size!=sizeof(m->key)-1){ ret=PICOKEYS_EXEC_ERROR; }
	}
	if(ret==0){
		int n=x509_create_cert(&ecdsa,m->cert,sizeof(m->cert));
		if(n<=0 || (size_t)n>sizeof(m->cert)){ ret=PICOKEYS_EXEC_ERROR; }
		else{ m->cert_len=(size_t)n; }
	}
	mbedtls_ecdsa_free(&ecdsa);
	if(ret!=0){ return ret; }
	uint8_t base[32];
	derive_kbase(base);
	m->key[0]=0x01;
	ret=aes_encrypt(CONST_BYTE_ARRAY(base,sizeof(base)),pico_serial_hash,PICOKEYS_AES_MODE_CBC,BYTE_ARRAY(m->key+1,sizeof(m->key)-1));
	mbedtls_platform_zeroize(base,sizeof(base));
	if(ret!=0){ return ret; }
	if(random_fill_buffer(BYTE_ARRAY(m->auth,sizeof(m->auth)))!=0 || random_fill_buffer(BYTE_ARRAY(m->persistent_auth,sizeof(m->persistent_auth)))!=0 || random_fill_buffer(BYTE_ARRAY(m->state,sizeof(m->state)))!=0){ return PICOKEYS_EXEC_ERROR; }
	return keycore_rng_available()==0 ? PICOKEYS_OK : PICOKEYS_EXEC_ERROR;
}

static int keycore_commit_reset_material(const keycore_reset_material_t *m){
	const uint8_t counter[4]={0};
	const uint8_t largeblob[]={0x80,0x76,0xbe,0x8b,0x52,0x8d,0x00,0x75,0xf7,0xaa,0xe9,0x8d,0x6f,0xa5,0x7a,0x6d,0x3c};
	const struct { uint16_t fid; const uint8_t *data; size_t size; } records[]={
		{EF_KEY_DEV,m->key,sizeof(m->key)}, {EF_EE_DEV,m->cert+sizeof(m->cert)-m->cert_len,m->cert_len},
		{EF_AUTHTOKEN,m->auth,sizeof(m->auth)}, {EF_PAUTHTOKEN,m->persistent_auth,sizeof(m->persistent_auth)},
		{EF_DEV_STATE,m->state,sizeof(m->state)}, {EF_COUNTER,counter,sizeof(counter)}, {EF_LARGEBLOB,largeblob,sizeof(largeblob)}
	};
	const size_t count=sizeof(records)/sizeof(records[0]);
	for(size_t i=0;i<count;++i){ if(!file_search_by_fid(records[i].fid,NULL,SPECIFY_EF)){ return PICOKEYS_EXEC_ERROR; } }
	// この境界以降は新しい乱数を生成しない。消去や書込みの失敗に対する原子性は別途必要。
	fido_init_ok=false;
	keycore_reset_pin_state();
	fido_object_authorization_session_invalidate();
	keydev_unlocked=false;
	has_keydev_dec=false;
	mbedtls_platform_zeroize(keydev_dec,sizeof(keydev_dec));
	mbedtls_platform_zeroize(session_pin,sizeof(session_pin));
	mbedtls_platform_zeroize(&paut,sizeof(paut));
	mbedtls_platform_zeroize(&ppaut,sizeof(ppaut));
	mbedtls_platform_zeroize(certdev_sha256,sizeof(certdev_sha256));
	file_initialize_flash(true);
	if(!flash_commit_sync(500)){ return PICOKEYS_EXEC_ERROR; }
	file_scan_flash();
	if(file_has_data(file_search_by_fid(EF_PIN,NULL,SPECIFY_EF)) || file_has_data(file_search_by_fid(EF_KEY_DEV_ENC,NULL,SPECIFY_EF))){ return PICOKEYS_EXEC_ERROR; }
	for(size_t i=0;i<count;++i){
		file_t *ef=file_search_by_fid(records[i].fid,NULL,SPECIFY_EF);
		if(!ef || file_has_data(ef)){ return PICOKEYS_EXEC_ERROR; }
	}
	for(size_t i=0;i<count;++i){
		file_t *ef=file_search_by_fid(records[i].fid,NULL,SPECIFY_EF);
		int ret=file_put_data(ef,CONST_BYTE_ARRAY(records[i].data,records[i].size));
		if(ret!=PICOKEYS_OK){ return ret; }
	}
	if(!flash_commit_sync(500)){ return PICOKEYS_EXEC_ERROR; }
	file_scan_flash();
	for(size_t i=0;i<count;++i){
		file_t *ef=file_search_by_fid(records[i].fid,NULL,SPECIFY_EF);
		if(file_get_size(ef)!=records[i].size || !file_get_data(ef) || mbedtls_ct_memcmp(file_get_data(ef),records[i].data,records[i].size)!=0){ return PICOKEYS_EXEC_ERROR; }
	}
	int ret=scan_files_fido_checked(false);
	if(ret!=PICOKEYS_OK){ return ret; }
	needs_power_cycle=false;
	fido_init_ok=true;
	return PICOKEYS_OK;
}

int keycore_reset_fido(void){
#if defined(PICO_PLATFORM)
	// Flash同期を待てないcore0では消去前に拒否する。
	if(get_core_num()!=1){ return PICOKEYS_EXEC_ERROR; }
#endif
	// 証明書を含む作業領域はスタックを圧迫しないよう一時的に確保する。
	keycore_reset_material_t *m=calloc(1,sizeof(*m));
	if(!m){ return PICOKEYS_EXEC_ERROR; }
	int ret=keycore_prepare_reset_material(m);
	if(ret==PICOKEYS_OK){ ret=keycore_commit_reset_material(m); }
	mbedtls_platform_zeroize(m,sizeof(*m));
	free(m);
	return ret;
}

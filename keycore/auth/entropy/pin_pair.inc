// 隔離評価版専用。新PINと鍵の組を保存してから反映する。
#if defined(PICO_PLATFORM)
#include "pico/multicore.h"
#endif
#define KEYCORE_PIN_PAIR_SIZE (4+35+61+32)
static bool keycore_pin_pair_fault=false, keycore_pin_pair_ready=false;

bool keycore_pin_storage_available(void){ return keycore_pin_pair_ready && !keycore_pin_pair_fault; }
static bool pin_pair_can_sync(void){
#if defined(PICO_PLATFORM)
	return get_core_num()==1;
#else
	return true;
#endif
}
static int pin_pair_fail(void){
	keycore_pin_pair_fault=true;
	keycore_pin_pair_ready=false;
	keydev_unlocked=false;
	has_keydev_dec=false;
	mbedtls_platform_zeroize(keydev_dec,sizeof(keydev_dec));
	mbedtls_platform_zeroize(session_pin,sizeof(session_pin));
	fido_object_authorization_session_invalidate();
	return PICOKEYS_EXEC_ERROR;
}
int keycore_latch_pin_storage_fault(void){ return pin_pair_fail(); }
static int pin_pair_tag(const uint8_t *record,uint8_t tag[32]){
	uint8_t base[32];
	derive_kbase(base);
	int ret=mbedtls_md_hmac(mbedtls_md_info_from_type(MBEDTLS_MD_SHA256),base,sizeof(base),record,KEYCORE_PIN_PAIR_SIZE-32,tag);
	mbedtls_platform_zeroize(base,sizeof(base));
	return ret;
}
static bool pin_pair_valid(const uint8_t *record){
	uint8_t tag[32];
	bool valid=memcmp(record,"KCP1",4)==0 && record[4]==MAX_PIN_RETRIES && record[6]==1 && record[39]==3 && pin_pair_tag(record,tag)==0 && mbedtls_ct_memcmp(tag,record+KEYCORE_PIN_PAIR_SIZE-32,32)==0;
	mbedtls_platform_zeroize(tag,sizeof(tag));
	return valid;
}
static bool pin_pair_equal(file_t *file,const uint8_t *data,size_t size){
	return file && file_get_size(file)==size && file_get_data(file) && mbedtls_ct_memcmp(file_get_data(file),data,size)==0;
}
static bool pin_pair_write(file_t *file,const uint8_t *data,size_t size){
	if(pin_pair_equal(file,data,size)){ return true; }
	return file && file_put_data(file,CONST_BYTE_ARRAY(data,size))==PICOKEYS_OK && flash_commit_sync(500) && pin_pair_equal(file,data,size);
}
// 新しい組だけを反映する。旧PINを復元して試行回数を戻す処理は行わない。
static int pin_pair_apply(file_t *journal,const uint8_t *record){
	file_t *pin=file_search_by_fid(EF_PIN,NULL,SPECIFY_EF);
	file_t *key=file_search_by_fid(EF_KEY_DEV,NULL,SPECIFY_EF);
	if(!pin_pair_valid(record) || !pin || !key || !pin_pair_write(key,record+39,61) || !pin_pair_write(pin,record+4,35)){ return pin_pair_fail(); }
	if(flash_clear_file(journal)!=PICOKEYS_OK || !flash_commit_sync(500)){ return pin_pair_fail(); }
	// RAMのポインタだけでなく再走査後にも意図レコード消失と新しい組を確認する。
	file_scan_flash();
	journal=file_search_by_fid(EF_KEYCORE_PIN_PAIR,NULL,SPECIFY_EF);
	if(!journal || journal->data || !pin_pair_equal(file_search_by_fid(EF_PIN,NULL,SPECIFY_EF),record+4,35) || !pin_pair_equal(file_search_by_fid(EF_KEY_DEV,NULL,SPECIFY_EF),record+39,61)){ return pin_pair_fail(); }
	return PICOKEYS_OK;
}
static int keycore_recover_pin_pair(void){
	if(keycore_pin_pair_fault){ return PICOKEYS_EXEC_ERROR; }
	file_t *journal=file_search_by_fid(EF_KEYCORE_PIN_PAIR,NULL,SPECIFY_EF);
	if(!journal){ return pin_pair_fail(); }
	if(!journal->data){ keycore_pin_pair_ready=true; return PICOKEYS_OK; }
	if(!pin_pair_can_sync() || file_get_size(journal)!=KEYCORE_PIN_PAIR_SIZE || !file_get_data(journal)){ return pin_pair_fail(); }
	uint8_t record[KEYCORE_PIN_PAIR_SIZE];
	memcpy(record,file_get_data(journal),sizeof(record));
	int ret=pin_pair_apply(journal,record);
	if(ret==PICOKEYS_OK){ keycore_pin_pair_ready=true; }
	mbedtls_platform_zeroize(record,sizeof(record));
	return ret;
}
int keycore_commit_pin_pair(const uint8_t pin[35],const uint8_t wrapped[61]){
	if(!keycore_pin_storage_available() || !pin_pair_can_sync() || !pin || !wrapped || pin[0]!=MAX_PIN_RETRIES || pin[2]!=1 || wrapped[0]!=3){ return PICOKEYS_EXEC_ERROR; }
	file_t *journal=file_search_by_fid(EF_KEYCORE_PIN_PAIR,NULL,SPECIFY_EF);
	if(!journal || journal->data || !file_search_by_fid(EF_PIN,NULL,SPECIFY_EF) || !file_search_by_fid(EF_KEY_DEV,NULL,SPECIFY_EF)){ return pin_pair_fail(); }
	uint8_t record[KEYCORE_PIN_PAIR_SIZE];
	memcpy(record,"KCP1",4);
	memcpy(record+4,pin,35);
	memcpy(record+39,wrapped,61);
	int ret=pin_pair_tag(record,record+KEYCORE_PIN_PAIR_SIZE-32);
	if(ret==0){
		keycore_pin_pair_ready=false;
		if(!pin_pair_write(journal,record,sizeof(record))){ ret=pin_pair_fail(); }
		else{ ret=pin_pair_apply(journal,record); }
		if(ret==PICOKEYS_OK){ keycore_pin_pair_ready=true; }
	}
	mbedtls_platform_zeroize(record,sizeof(record));
	return ret;
}

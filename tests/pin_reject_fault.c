#include <assert.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

enum { PIN_RETRY_COUNT_MASK=0x7f,PIN_RETRY_POWER_CYCLE=0x80,CTAP2_ERR_PIN_INVALID=1,CTAP2_ERR_PIN_BLOCKED,CTAP2_ERR_PIN_AUTH_BLOCKED,CTAP2_ERR_PROCESSING };
static bool needs_power_cycle,keydev_unlocked,hkey_init;
static uint8_t new_pin_mismatches,session_pin[32],hkey[32],persisted;
static struct { unsigned permissions; } ppaut;
static int dummy_file,*ef_pin=&dummy_file;
static unsigned fault,step,stores,regens,rotations,stops,invalidations,frees;
static bool expected_lock;
static void stopUsingPinUvAuthToken(void){ ++stops; }
static void fido_object_authorization_session_invalidate(void){ ++invalidations; }
static void mbedtls_platform_zeroize(void *p,size_t n){ memset(p,0,n); }
static bool persist_pin_retry_counter(int *file,const uint8_t *pin,uint16_t len){ assert(file==ef_pin && (len==34 || len==35) && needs_power_cycle && pin[0]&0x80); ++stores; if(++step==fault){ return false; } persisted=pin[0]; return true; }
static int regenerate(void){ assert(stops==1 && invalidations==1 && !ppaut.permissions && !keydev_unlocked); assert(!expected_lock || (persisted&0x80)); ++regens; return ++step==fault ? -1 : 0; }
static int resetPinUvAuthToken(void){ assert(regens==1); ++rotations; return ++step==fault ? -1 : 0; }
static void mbedtls_ecdh_free(void *p){ assert(p==&hkey); ++frees; }
#include "../keycore/auth/entropy/pin_reject.inc"

static void test(uint8_t prior,uint8_t retries,bool locked,unsigned inject,uint16_t len){
	uint8_t pin[35]={0}; pin[0]=retries|(locked?0x80:0); persisted=pin[0];
	fault=inject; step=stores=regens=rotations=stops=invalidations=frees=0;
	new_pin_mismatches=prior; needs_power_cycle=false; hkey_init=keydev_unlocked=true; ppaut.permissions=1;
	memset(session_pin,0xaa,sizeof(session_pin)); memset(hkey,0xbb,sizeof(hkey));
	expected_lock=retries && (locked || prior>=2);
	bool needs_store=expected_lock&&!locked;
	int status=keycore_reject_wrong_pin(pin,len);
	int nominal=!retries?CTAP2_ERR_PIN_BLOCKED:expected_lock?CTAP2_ERR_PIN_AUTH_BLOCKED:CTAP2_ERR_PIN_INVALID;
	assert(status==(inject?CTAP2_ERR_PROCESSING:nominal));
	assert(needs_power_cycle==expected_lock && stores==(unsigned)needs_store);
	assert(stops==1 && invalidations==1 && !keydev_unlocked && !ppaut.permissions);
	for(size_t i=0;i<32;++i){ assert(!session_pin[i]); }
	if(needs_store && inject==1){ assert(!regens && !rotations && !(persisted&0x80)); }
	else{
		assert(regens==1 && !!(persisted&0x80)==(locked||expected_lock));
		bool regen_failed=inject==(needs_store?2u:1u);
		assert(hkey_init!=regen_failed && frees==(unsigned)regen_failed && rotations==(unsigned)!regen_failed);
	}
	assert((persisted&0x7f)==retries);
	assert(new_pin_mismatches==(uint8_t)(prior+(!locked&&retries?1:0)));
}
int main(void){
	unsigned cases=0;
	for(uint16_t len=34;len<=35;++len){
		for(unsigned i=0;i<=2;++i){ test(0,7,false,i,len); test(1,6,false,i,len); test(2,0,false,i,len); test(0,4,true,i,len); cases+=4; }
		for(unsigned i=0;i<=3;++i){ test(2,5,false,i,len); ++cases; }
	}
	printf("PIN reject ordering: %u cases PASS\n",cases);
	return 0;
}

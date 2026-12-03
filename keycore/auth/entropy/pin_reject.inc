// PIN照合失敗の試行回数・ロックを、乱数を必要とする処理より先に確定する。
static int keycore_reject_wrong_pin(uint8_t pin_data[35], uint16_t len){
	const uint8_t retries=pin_data[0]&PIN_RETRY_COUNT_MASK;
	const bool locked=(pin_data[0]&PIN_RETRY_POWER_CYCLE)!=0;
	int status=CTAP2_ERR_PIN_INVALID;
	stopUsingPinUvAuthToken();
	ppaut.permissions=0;
	fido_object_authorization_session_invalidate();
	keydev_unlocked=false;
	mbedtls_platform_zeroize(session_pin,sizeof(session_pin));
	if(!retries){ status=CTAP2_ERR_PIN_BLOCKED; }
	else if(locked || ++new_pin_mismatches>=3){
		needs_power_cycle=true;
		status=CTAP2_ERR_PIN_AUTH_BLOCKED;
		if(!locked){
			pin_data[0]|=PIN_RETRY_POWER_CYCLE;
			if(!persist_pin_retry_counter(ef_pin,pin_data,len)){ return CTAP2_ERR_PROCESSING; }
		}
	}
	// 再鍵生成に失敗しても、確定済みのPIN制限は変更しない。
	if(regenerate()!=0){
		if(hkey_init){ mbedtls_ecdh_free(&hkey); }
		mbedtls_platform_zeroize(&hkey,sizeof(hkey));
		hkey_init=false;
		return CTAP2_ERR_PROCESSING;
	}
	if(resetPinUvAuthToken()!=0){ return CTAP2_ERR_PROCESSING; }
	return status;
}

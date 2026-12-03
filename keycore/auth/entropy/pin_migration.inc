// PIN照合成功後にだけ呼ぶ。旧PIN/鍵の組を中間形式へ書き戻さない。
static int keycore_finish_verified_pin(uint8_t pin_data[35], bool legacy, const uint8_t pin_hash[16]){
	const uint8_t *stored=file_get_data(ef_keydev);
	size_t size=file_get_size(ef_keydev);
	bool current=stored && size==61 && stored[0]==3;
	bool external=!stored && file_has_data(ef_keydev_enc);
	uint8_t next_session[32], key[32], wrapped[61];
	int ret=PICOKEYS_EXEC_ERROR;
	pin_derive_session(CONST_BYTE_ARRAY(pin_hash,16),next_session);
	pin_data[0]=MAX_PIN_RETRIES;
	if(!legacy && current){
		// PIN検証値と実際の暗号化鍵の組が一致することを確認してから認証を許可する。
		keydev_unlocked=false;
		memcpy(session_pin,next_session,sizeof(next_session));
		ret=load_keydev(key);
		if(ret==PICOKEYS_OK && (!keydev_unlocked || !persist_pin_retry_counter(ef_pin,pin_data,35))){ ret=PICOKEYS_EXEC_ERROR; }
	}else if(!legacy && external){
		if(persist_pin_retry_counter(ef_pin,pin_data,35)){ ret=PICOKEYS_OK; }
	}else if(!external && keycore_rng_reseed()==0){
		// 旧形式では旧KDFを鍵読込みにだけ使う。
		if(legacy){ hash_multi(CONST_BYTE_ARRAY(pin_hash,16),session_pin); }
		else{ memcpy(session_pin,next_session,sizeof(next_session)); }
		ret=load_keydev(key);
		if(ret==PICOKEYS_OK){ ret=keycore_prepare_pin_wrapped_key(key,next_session,wrapped); }
		if(ret==PICOKEYS_OK){
			pin_data[2]=1;
			pin_derive_verifier(CONST_BYTE_ARRAY(pin_hash,16),pin_data+3);
			ret=keycore_commit_pin_pair(pin_data,wrapped);
			if(ret==PICOKEYS_OK){ keycore_refresh_pin_token_views(); keydev_unlocked=true; }
		}
	}
	if(ret==PICOKEYS_OK){ memcpy(session_pin,next_session,sizeof(next_session)); }
	else{ mbedtls_platform_zeroize(session_pin,sizeof(session_pin)); keydev_unlocked=false; stopUsingPinUvAuthToken(); ppaut.permissions=0; fido_object_authorization_session_invalidate(); }
	mbedtls_platform_zeroize(next_session,sizeof(next_session));
	mbedtls_platform_zeroize(key,sizeof(key));
	mbedtls_platform_zeroize(wrapped,sizeof(wrapped));
	return ret;
}

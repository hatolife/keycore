#pragma once
// NXP HostCrypto Userの非公開フック。通信専用のAES-128と一度分のチャレンジに限定する。
#include <fsl_sss_user_apis.h>

typedef struct {
	sss_user_impl_session_t session;
	sss_user_impl_key_store_t store;
	uint8_t challenge[8];
	uint8_t message[128];
	bool fresh;
} kc_scp_host;

void kc_scp_init(kc_scp_host* host, const uint8_t* challenge);
void kc_scp_key(kc_scp_host* host, sss_object_t* object, const uint8_t* value);

#pragma once
#include "fido_element.hpp"
#include "../secret/secret_buffer.hpp"
#include <cbor.h>
extern "C" {
#include <mbedtls/constant_time.h>
}
#include <mbedtls/md.h>

namespace keycore {
// 0129・0132。固定版TinyCBORで確定長・最短表現の既知フィールドを順に読む。
// 受信バッファは保護側で所有し、解析中に書き換えない。
class CtapFields {
protected:
	using Byte=std::uint8_t;
	using Size=std::size_t;
	using Value=CborValue;
	ElementHash rp_{},client_{},command_{};
	SecretBuffer<32> param_;
	bool proof_=false, ready_=false;
	static unsigned head(const Value& v){
		return cbor_value_at_end(&v) || !cbor_value_is_valid(&v)?256u:*cbor_value_get_next_byte(&v);
	}
	static bool scalar(Value& v,Byte b){ return head(v)==b && !cbor_value_advance_fixed(&v); }
	static bool done(Value& outer,const Value& inner){
		return cbor_value_at_end(&inner) && !cbor_value_leave_container(&outer,&inner);
	}
	static bool string(Value& v,bool text,const Byte*& p,Size& n,Size min,Size max){
		if(!(text?cbor_value_is_text_string(&v):cbor_value_is_byte_string(&v)) ||
			cbor_value_get_string_length(&v,&n) || n<min || n>max){ return false; }
		const auto header=Size(text?0x60:0x40)+(n<24?n:n<256?24:25);
		if(header!=head(v) || cbor_value_begin_string_iteration(&v)){ return false; }
		const char* chars=nullptr;
		Size length=0;
		if(text){
			if(cbor_value_get_text_string_chunk(&v,&chars,&length,&v)){ return false; }
			p=reinterpret_cast<const Byte*>(chars);
		}else if(cbor_value_get_byte_string_chunk(&v,&p,&length,&v)){ return false; }
		return p && length==n && cbor_value_string_iteration_at_end(&v) && !cbor_value_finish_string_iteration(&v);
	}
	template<Size N> static bool name(Value& v,const char (&word)[N]){
		const Byte* p;
		Size n;
		return string(v,true,p,n,N-1,N-1) && std::equal(p,p+n,word);
	}
	static bool field(Value& v,Byte* out){
		const Byte* p;
		Size n;
		if(!string(v,false,p,n,32,32)){ return false; }
		std::copy_n(p,n,out);
		return true;
	}
	// この評価では小文字のASCIIドメイン名に限定する。正規化や公開接尾辞判定を代行しない。
	static bool domain(const Byte* p,Size n){
		Size start=0;
		bool alphabetic=true;
		for(Size i=0;i<=n;++i){
			if(i==n || p[i]=='.'){
				const Size length=i-start;
				if(!length || length>63 || p[start]=='-' || p[i-1]=='-' ||
					(length>=4 && p[start+2]=='-' && p[start+3]=='-')){ return false; }
				if(i==n){ return start && length>=2 && alphabetic; }
				start=i+1; alphabetic=true;
			}else if(p[i]<'a' || p[i]>'z'){
				if(p[i]!='-' && (p[i]<'0' || p[i]>'9')){ return false; }
				alphabetic=false;
			}
		}
		return false;
	}
	bool relyingParty(Value& v){
		const Byte* p;
		Size n;
		return string(v,true,p,n,4,253) && domain(p,n) && !mbedtls_sha256(p,n,rp_.data(),0);
	}
	static bool descriptorId(Value& list,ElementHash& hash){
		Value item;
		const Byte* p;
		Size n;
		return head(list)==0xa2 && !cbor_value_enter_container(&list,&item) &&
			name(item,"id") && string(item,false,p,n,16,1023) && !mbedtls_sha256(p,n,hash.data(),0) &&
			name(item,"type") && name(item,"public-key") && done(list,item) && hash!=ElementHash{};
	}
	void reset(){
		param_.clear();
		rp_={}; client_={}; command_={};
		proof_=ready_=false;
	}
public:
	bool ready() const{ return ready_; }
	bool withProof() const{ return proof_; }
	const ElementHash& rp() const{ return rp_; }
	const ElementHash& client() const{ return client_; }
	const ElementHash& command() const{ return command_; }
	// 使用権限、検証結果、有効期間、RP、接続は保護側で別途照合する。
	bool authenticated(const SecretBuffer<32>& token) const{
		SecretBuffer<32> mac;
		const auto* md=mbedtls_md_info_from_type(MBEDTLS_MD_SHA256);
		return ready_ && proof_ && md && mbedtls_ct_memcmp(token.data(),mac.data(),mac.size())!=0 &&
			!mbedtls_md_hmac(md,token.data(),token.size(),client_.data(),client_.size(),mac.data()) &&
			!mbedtls_ct_memcmp(mac.data(),param_.data(),mac.size());
	}
};
}

#pragma once
#include "fido_element.hpp"
#include "../secret/secret_buffer.hpp"
#include <cbor.h>
extern "C" {
#include <mbedtls/constant_time.h>
}
#include <mbedtls/md.h>

namespace keycore {
// 0129。保護側で受領済みの不変なCTAP2 getAssertion要求だけを扱う。
// TinyCBORで既知の型を順番に読み、不定長・重複・非最短表現・未知の項目を通さない。
class AssertionCommand {
	using Byte=std::uint8_t;
	using Size=std::size_t;
	using Value=CborValue;
	ElementHash rp_{},credential_{},client_{},command_{};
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
	bool descriptor(Value& v){
		Value list,item;
		const Byte* p;
		Size n;
		return head(v)==0x81 && !cbor_value_enter_container(&v,&list) &&
			head(list)==0xa2 && !cbor_value_enter_container(&list,&item) &&
			name(item,"id") && string(item,false,p,n,16,1023) &&
			!mbedtls_sha256(p,n,credential_.data(),0) && name(item,"type") && name(item,"public-key") &&
			done(list,item) && done(v,list);
	}
	static bool options(Value& v,bool proof){
		Value fields;
		const auto kind=head(v);
		if(kind<0xa0 || kind>0xa2 || cbor_value_enter_container(&v,&fields)){ return false; }
		if(kind==0xa0){ return done(v,fields); }
		// UPは常に必須。内蔵UVの指定、プロトコル2とuvの同時指定は対象外。
		if(kind==0xa1 && !proof){
			auto candidate=fields;
			if(name(candidate,"uv")){ return scalar(candidate,0xf4) && done(v,candidate); }
		}
		return name(fields,"up") && scalar(fields,0xf5) &&
			(kind!=0xa2 || (!proof && name(fields,"uv") && scalar(fields,0xf4))) && done(v,fields);
	}
	bool decode(const Byte* data,Size n){
		CborParser parser;
		Value root,fields;
		if(!data || n<2 || n>Limit || data[0]!=2 || cbor_parser_init(data+1,n-1,0,&parser,&root)){ return false; }
		const auto kind=head(root);
		if(kind<0xa3 || kind>0xa6 || cbor_value_enter_container(&root,&fields)){ return false; }
		proof_=kind>=0xa5;
		return scalar(fields,1) && relyingParty(fields) && scalar(fields,2) && field(fields,client_.data()) &&
			scalar(fields,3) && descriptor(fields) &&
			((kind!=0xa4 && kind!=0xa6) || (scalar(fields,5) && options(fields,proof_))) &&
			(!proof_ || (scalar(fields,6) && field(fields,param_.data()) && scalar(fields,7) && scalar(fields,2))) &&
			done(root,fields) && cbor_value_at_end(&root) && cbor_value_get_next_byte(&root)==data+n &&
			rp_!=ElementHash{} && client_!=ElementHash{} && credential_!=ElementHash{};
	}
public:
	static constexpr Size Limit=1384;
	AssertionCommand()=default;
	AssertionCommand(const AssertionCommand&)=delete;
	AssertionCommand& operator=(const AssertionCommand&)=delete;
	bool parse(const Byte* data,Size n){
		clear();
		if(!decode(data,n) || mbedtls_sha256(data,n,command_.data(),0)){ clear(); return false; }
		ready_=true;
		return true;
	}
	void clear(){
		param_.clear();
		rp_={}; credential_={}; client_={}; command_={};
		proof_=ready_=false;
	}
	bool ready() const{ return ready_; }
	bool withProof() const{ return proof_; }
	const ElementHash& rp() const{ return rp_; }
	const ElementHash& credential() const{ return credential_; }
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

#pragma once
#include "ctap_fields.hpp"

namespace keycore {
// 0129。保護側で受領済みのCTAP2 getAssertion。候補は1件に限る。
class AssertionCommand:public CtapFields {
	ElementHash credential_{};
	bool descriptor(Value& v){
		Value list;
		return head(v)==0x81 && !cbor_value_enter_container(&v,&list) &&
			descriptorId(list,credential_) && done(v,list);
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
	void clear(){ reset(); credential_={}; }
	const ElementHash& credential() const{ return credential_; }
};
}

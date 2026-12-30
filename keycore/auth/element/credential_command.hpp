#pragma once
#include "ctap_fields.hpp"
#include <utf8_p.h>

namespace keycore {
// 0132。CTAP2 makeCredentialのうち、非発見可能なES256・プロトコル2だけを受ける。
// 個人情報を含む名前とアイコンは型と文字列だけを検査し、参照も表示もしない。
class CredentialCommand:public CtapFields {
	SecretBuffer<64> user_;
	Size userSize_=0,excluded_=0;
	std::array<ElementHash,4> exclude_{};
	bool extension_=false;

	static bool label(Value& v,Size limit){
		const Byte* p;
		Size n;
		if(!string(v,true,p,n,0,limit)){ return false; }
		const auto* end=p+n;
		while(p!=end){
			const auto code=get_utf8(&p,end);
			if(!code || code==UINT32_MAX){ return false; }
		}
		return true;
	}
	template<Size N> static bool optionalLabel(Value& v,const char (&key)[N],Size limit){
		if(cbor_value_at_end(&v)){ return true; }
		auto copy=v;
		if(!name(copy,key)){ return true; }
		if(!label(copy,limit)){ return false; }
		v=copy;
		return true;
	}
	bool entity(Value& v,bool user){
		Value fields;
		const auto kind=head(v);
		if(kind<0xa1 || kind>(user?0xa4u:0xa3u) || cbor_value_enter_container(&v,&fields) ||
			!name(fields,"id")){ return false; }
		if(user){
			const Byte* p;
			if(!string(fields,false,p,userSize_,1,user_.size())){ return false; }
			std::copy_n(p,userSize_,user_.data());
		}else if(!relyingParty(fields)){ return false; }
		return optionalLabel(fields,"icon",256) && optionalLabel(fields,"name",64) &&
			(!user || optionalLabel(fields,"displayName",64)) && done(v,fields);
	}
	static bool algorithm(Value& v){
		Value list,item;
		return head(v)==0x81 && !cbor_value_enter_container(&v,&list) && head(list)==0xa2 &&
			!cbor_value_enter_container(&list,&item) && name(item,"alg") && scalar(item,0x26) &&
			name(item,"type") && name(item,"public-key") && done(list,item) && done(v,list);
	}
	bool excludes(Value& v){
		Value list;
		const auto kind=head(v);
		if(kind<0x80 || kind>0x80+exclude_.size() || cbor_value_enter_container(&v,&list)){ return false; }
		for(;excluded_<kind-0x80;++excluded_){
			auto& hash=exclude_[excluded_];
			if(!descriptorId(list,hash)){ return false; }
			for(Size j=0;j<excluded_;++j){
				if(hash==exclude_[j]){ return false; }
			}
		}
		return done(v,list);
	}
	static bool options(Value& v){
		Value opts;
		if(head(v)<0xa0 || head(v)>0xa2 || cbor_value_enter_container(&v,&opts)){ return false; }
		if(!cbor_value_at_end(&opts)){
			auto candidate=opts;
			if(name(candidate,"rk")){
				if(!scalar(candidate,0xf4)){ return false; }
				opts=candidate;
			}
		}
		return (cbor_value_at_end(&opts) || (name(opts,"up") && scalar(opts,0xf5))) && done(v,opts);
	}
	bool decode(const Byte* data,Size n){
		CborParser parser;
		Value root,fields;
		if(!data || n<2 || n>Limit || data[0]!=1 || cbor_parser_init(data+1,n-1,0,&parser,&root) ||
			head(root)<0xa6 || head(root)>0xa9 || cbor_value_enter_container(&root,&fields)){ return false; }
		if(!scalar(fields,1) || !field(fields,client_.data()) || !scalar(fields,2) || !entity(fields,false) ||
			!scalar(fields,3) || !entity(fields,true) || !scalar(fields,4) || !algorithm(fields)){ return false; }
		if(head(fields)==5 && (!scalar(fields,5) || !excludes(fields))){ return false; }
		if(head(fields)==6){
			Value ext;
			if(!scalar(fields,6) || head(fields)!=0xa1 || cbor_value_enter_container(&fields,&ext) ||
				!name(ext,"credProtect") || !scalar(ext,3) || !done(fields,ext)){ return false; }
			extension_=true;
		}
		if(head(fields)==7 && (!scalar(fields,7) || !options(fields))){ return false; }
		return scalar(fields,8) && field(fields,param_.data()) && scalar(fields,9) && scalar(fields,2) &&
			done(root,fields) && cbor_value_at_end(&root) && cbor_value_get_next_byte(&root)==data+n &&
			rp_!=ElementHash{} && client_!=ElementHash{};
	}
public:
	static constexpr Size Limit=1024;
	CredentialCommand()=default;
	CredentialCommand(const CredentialCommand&)=delete;
	CredentialCommand& operator=(const CredentialCommand&)=delete;
	void clear(){
		reset(); user_.clear(); userSize_=excluded_=0; exclude_={}; extension_=false;
	}
	bool parse(const Byte* data,Size n){
		clear();
		if(!decode(data,n) || mbedtls_sha256(data,n,command_.data(),0)){ clear(); return false; }
		proof_=ready_=true;
		return true;
	}
	const Byte* user() const{ return user_.data(); }
	Size userSize() const{ return userSize_; }
	Size excluded() const{ return excluded_; }
	const ElementHash* exclusions() const{ return exclude_.data(); }
	bool credProtect() const{ return extension_; }
};
}

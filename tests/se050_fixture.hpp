#pragma once
#include "se050_requests.hpp"
#include "../keycore/platform/rp2350/assertion_gateway.hpp"
#include <openssl/core_names.h>
#include <openssl/evp.h>
#include <openssl/sha.h>
#include <cstdlib>
#include <functional>
#include <iostream>
#include <vector>

namespace {
using Bytes=std::vector<Byte>;
#define CHECK(x) do { if(!(x)){ std::cerr<<__LINE__<<": "<<#x<<'\n'; std::exit(1); } }while(false)
ElementHash digest(Byte flags){
	const auto auth=data(flags); const auto hash=client();
	Bytes message(auth.begin(),auth.end()); message.insert(message.end(),hash.begin(),hash.end());
	ElementHash d; CHECK(SHA256(message.data(),message.size(),d.data())); return d;
}

// 試験鍵を模擬チップ内でのみ所有する。公開点とDER署名をMbed TLSと相互検証する。
class Wire {
	EVP_PKEY* private_=nullptr;
	ElementPoint point_{};
	void generate(){
		CHECK(!private_);
		private_=EVP_PKEY_Q_keygen(nullptr,nullptr,"EC","prime256v1");
		std::size_t size=0;
		CHECK(private_ && EVP_PKEY_get_octet_string_param(private_,OSSL_PKEY_PARAM_PUB_KEY,
			point_.data(),point_.size(),&size)==1 && size==point_.size());
	}
	Bytes signature(const Byte* input){
		CHECK(private_);
		EVP_PKEY_CTX* ctx=EVP_PKEY_CTX_new(private_,nullptr);
		CHECK(ctx && EVP_PKEY_sign_init(ctx)==1 && EVP_PKEY_CTX_set_signature_md(ctx,EVP_sha256())==1);
		Bytes der(72); std::size_t size=der.size();
		CHECK(EVP_PKEY_sign(ctx,der.data(),&size,input,32)==1);
		EVP_PKEY_CTX_free(ctx); der.resize(size); return der;
	}
	static Bytes tlv(const Bytes& value){
		Bytes bytes{0x41,static_cast<Byte>(value.size())};
		bytes.insert(bytes.end(),value.begin(),value.end()); return bytes;
	}
public:
	Wire()=default;
	Wire(const Wire&)=delete;
	Wire& operator=(const Wire&)=delete;
	~Wire(){ EVP_PKEY_free(private_); }
	enum Fault { None, WrongVersion, InvalidMemory, Full, WrongKind, Transient, Swap, InvalidPoint, InvalidSignature,
		Truncated, Overrun, BadTag, BadLength, BadStatus, Disconnect, Lose, Extra, NoDelete, Exists, WrongDigest };
	Fault fault=None;
	bool online=true;
	ElementHash signingDigest{};
	// 0132。生成後にしか判明しない公開点を含む自己署名を、別実装で照合する場合だけ記録する。
	ElementHash* attestation=nullptr;
	unsigned calls=0, generateCount=0, signCount=0, deleteCount=0, faultAt=0;
	std::function<void(unsigned)> after;
	bool authenticated(const ElementIdentity& identity,const std::array<Byte,16>& session) const{
		return online && identity==profile().identity && session==profile().session;
	}
	bool exchange(const Byte* tx,std::size_t length,Byte* rx,std::size_t capacity,std::size_t& size){
		++calls;
		const auto mode=(faultAt && calls!=faultAt)?None:fault;
		const Bytes command(tx,tx+length);
		Bytes result;
		if(command==Bytes{0x80,4,0,0x20,0x0b}){
			const auto version=profile().version;
			result=tlv(Bytes(version.begin(),version.end()));
			if(mode==WrongVersion){ result[3]^=1; }
		}else if(command==Bytes{0x80,4,0,0x22,3,0x41,1,1,6}){
			result=tlv(mode==Full?Bytes{0,0}:mode==InvalidMemory?Bytes{0x80,0}:Bytes{0x7f,0xff});
		}else if(command==Bytes{0x80,4,0,0x27,6,0x41,4,0x4b,0x43,0,1,0}){
			result=tlv({static_cast<Byte>((private_ || mode==Exists)?1:2)});
		}else if(command==Bytes{0x80,1,0x61,0,29,0x11,18,8,0x4b,0x41,0,1,0x10,0x26,0,0,
			8,0,0,0,0,0x20,0,0,0,0x41,4,0x4b,0x43,0,1,0x42,1,3}){
			++generateCount; generate();
		}else if(command==Bytes{0x80,2,0,0x26,6,0x41,4,0x4b,0x43,0,1,0}){
			CHECK(private_); result={0x41,1,1,0x42,1,1};
			if(mode==WrongKind){ result[2]=3; }
			if(mode==Transient){ result[5]=2; }
		}else if(command==Bytes{0x80,2,0,0,6,0x41,4,0x4b,0x43,0,1,0}){
			CHECK(private_); result=tlv(Bytes(point_.begin(),point_.end()));
			if(mode==Swap){ result.back()^=1; }
			if(mode==InvalidPoint){ std::fill(result.begin()+3,result.end(),0); }
		}else if(command.size()==49 && Bytes(command.begin(),command.begin()+16)==
				Bytes{0x80,3,0x0c,9,43,0x41,4,0x4b,0x43,0,1,0x42,1,0x21,0x43,32}){
			++signCount; CHECK(command.back()==0);
			const auto expected=digest(), verified=digest(5);
			if(attestation){
				CHECK(*attestation==ElementHash{});
				std::copy_n(tx+16,32,attestation->begin());
			}else if(signingDigest!=ElementHash{}){ CHECK(std::equal(signingDigest.begin(),signingDigest.end(),tx+16)); }
			else{ CHECK(std::equal(expected.begin(),expected.end(),tx+16) || std::equal(verified.begin(),verified.end(),tx+16)); }
			ElementHash wrong{};
			result=tlv(signature(mode==WrongDigest?wrong.data():tx+16));
			if(mode==InvalidSignature){ result[2]^=1; }
		}else if(command==Bytes{0x80,4,0,0x28,6,0x41,4,0x4b,0x43,0,1}){
			++deleteCount; CHECK(private_);
			if(mode!=NoDelete){ EVP_PKEY_free(private_); private_=nullptr; point_={}; }
		}else{ CHECK(false); }
		if(after){ after(calls); }
		if(mode==Disconnect){ online=false; }
		if(mode==Lose){ return false; }
		if(mode==Overrun){ size=capacity+1; return true; }
		if(mode==BadTag && !result.empty()){ result[0]^=1; }
		if(mode==BadLength && result.size()>1){ ++result[1]; }
		if(mode==Extra){ result.push_back(0); }
		result.push_back(mode==BadStatus?0x69:0x90);
		if(mode!=Truncated){ result.push_back(0); }
		CHECK(result.size()<=capacity);
		std::copy(result.begin(),result.end(),rx); size=result.size(); return true;
	}
};
}

#pragma once
#include "credential_command.hpp"

namespace keycore {
struct CredentialReply {
	std::array<std::uint8_t,416> bytes{};
	std::uint16_t size=0;
};

// 0132。登録対象の公開鍵と資格情報IDを含む認証器データだけを自己署名する。
// AAGUIDは評価用の全0。証明書・個体識別子・秘密鍵を応答に含めない。
class CredentialResponse {
	using Byte=std::uint8_t;
	static constexpr unsigned Prefix=37+16+2, IdBytes=160, CoseBytes=77, ExtensionBytes=14;
	static constexpr unsigned Base=Prefix+IdBytes+CoseBytes;
	SecretBuffer<Base+ExtensionBytes+32> message_;
	unsigned size_=0;

	static bool cose(Byte* p,const ElementPoint& point){
		CborEncoder root,map;
		cbor_encoder_init(&root,p,CoseBytes,0);
		return point[0]==4 && !cbor_encoder_create_map(&root,&map,5) &&
			!cbor_encode_int(&map,1) && !cbor_encode_int(&map,2) &&
			!cbor_encode_int(&map,3) && !cbor_encode_int(&map,-7) &&
			!cbor_encode_int(&map,-1) && !cbor_encode_int(&map,1) &&
			!cbor_encode_int(&map,-2) && !cbor_encode_byte_string(&map,point.data()+1,32) &&
			!cbor_encode_int(&map,-3) && !cbor_encode_byte_string(&map,point.data()+33,32) &&
			!cbor_encoder_close_container(&root,&map) && cbor_encoder_get_buffer_size(&root,p)==CoseBytes;
	}
	static bool extension(Byte* p){
		CborEncoder root,map;
		cbor_encoder_init(&root,p,ExtensionBytes,0);
		return !cbor_encoder_create_map(&root,&map,1) && !cbor_encode_text_stringz(&map,"credProtect") &&
			!cbor_encode_int(&map,3) && !cbor_encoder_close_container(&root,&map) &&
			cbor_encoder_get_buffer_size(&root,p)==ExtensionBytes;
	}
public:
	void clear(){ message_.clear(); size_=0; }
	bool prepare(const CredentialCommand& cmd,const ElementHandle& h,const std::array<Byte,IdBytes>& id,
			std::uint32_t count,ElementHash& digest){
		clear(); digest={};
		ElementHash hash;
		if(!cmd.ready() || !h.key.valid() || !h.key.requireUv || h.key.rp!=cmd.rp() ||
			mbedtls_sha256(id.data(),id.size(),hash.data(),0) || hash!=h.key.credential){ return false; }
		auto* p=message_.data();
		std::copy(cmd.rp().begin(),cmd.rp().end(),p);
		p[32]=cmd.credProtect()?0xc5:0x45;
		for(unsigned i=0;i<4;++i){ p[36-i]=static_cast<Byte>(count>>(8*i)); }
		p[Prefix-1]=IdBytes;
		std::copy(id.begin(),id.end(),p+Prefix);
		if(!cose(p+Prefix+IdBytes,h.point) || (cmd.credProtect() && !extension(p+Base))){ return false; }
		const unsigned n=Base+(cmd.credProtect()?ExtensionBytes:0);
		std::copy(cmd.client().begin(),cmd.client().end(),p+n);
		if(mbedtls_sha256(p,n+32,digest.data(),0)){ digest={}; return false; }
		size_=n;
		return true;
	}
	// 呼出し元はチップの署名と権限を確認してから、成功した応答の先頭sizeバイトだけを渡す。
	bool pack(const ElementSignature& signature,CredentialReply& result) const{
		result={};
		if(!size_ || signature.size<8 || signature.size>signature.der.size()){ return false; }
		CborEncoder root,map,statement;
		auto* p=result.bytes.data()+1;
		cbor_encoder_init(&root,p,result.bytes.size()-1,0);
		if(cbor_encoder_create_map(&root,&map,3) ||
			cbor_encode_int(&map,1) || cbor_encode_text_stringz(&map,"packed") ||
			cbor_encode_int(&map,2) || cbor_encode_byte_string(&map,message_.data(),size_) ||
			cbor_encode_int(&map,3) || cbor_encoder_create_map(&map,&statement,2) ||
			cbor_encode_text_stringz(&statement,"alg") || cbor_encode_int(&statement,-7) ||
			cbor_encode_text_stringz(&statement,"sig") || cbor_encode_byte_string(&statement,signature.der.data(),signature.size) ||
			cbor_encoder_close_container(&map,&statement) || cbor_encoder_close_container(&root,&map)){
			result={}; return false;
		}
		result.size=static_cast<std::uint16_t>(cbor_encoder_get_buffer_size(&root,p)+1);
		return true;
	}
};
}

#pragma once
#include "es256_verify.hpp"

namespace keycore {
struct Se050Profile {
	ElementIdentity identity{};
	std::array<std::uint8_t,16> session{};
	// AN12413 VersionInfo。評価対象のアプレット版・機能・Secure Box版を保護側で指定する。
	std::array<std::uint8_t,7> version{};
};
struct Se050Capacity {
	std::uint16_t bytes=0;
	bool saturated=false;
};

// AN12413 Rev.2.12。アプレットの内側の短いAPDUだけを組み立てる。
// Wireは個体とセッションを認証し、既存実装による暗号化・双方向の認証・順序検査と排他を提供する。
// 平文I2C、未認証の応答、異なるセッションへの自動再接続は禁止する。
template<class Wire> class Se050P256 {
	template<class,class> friend class FidoElement;
	template<class,class> friend class RegisteredElement;
	template<class,class,class> friend class ElementRegistry;
	Wire& wire_;
	const Se050Profile profile_;
	bool attempted_=false, ready_=false, failed_=false, full_=true;
	using Byte=std::uint8_t;
	struct Response {
		std::array<Byte,80> data{};
		std::size_t size=0;
		bool tlv(std::size_t n) const{ return size==n+2 && data[0]==0x41 && data[1]==n; }
	};
	static void id(Byte* p,std::uint32_t value){
		for(unsigned i=0;i<4;++i){ p[i]=static_cast<Byte>(value>>(24-i*8)); }
	}
	bool connected() const{ return !failed_ && wire_.authenticated(profile_.identity,profile_.session); }
	bool fail(){ failed_=true; ready_=false; return false; }
	bool allowed(const ElementKey& key) const{
		// 評価用のID範囲だけを許す。予約オブジェクトや通信認証鍵を操作しない。
		return ready_ && key.valid() && key.identity==profile_.identity && (key.object>>16)==0x4b43 &&
			(key.object&0xffffu) && connected();
	}
	template<std::size_t N> bool exchange(const Byte (&command)[N],Response& response){
		response={};
		if(!connected() || !wire_.exchange(command,N,response.data.data(),response.data.size(),response.size) ||
			!connected() || response.size<2 || response.size>response.data.size()){ return fail(); }
		response.size-=2;
		if(response.data[response.size]!=0x90 || response.data[response.size+1]!=0){ return fail(); }
		return true;
	}
	bool exists(std::uint32_t object,bool& present){
		Byte command[]={0x80,0x04,0x00,0x27,6,0x41,4,0,0,0,0,0};
		id(command+7,object);
		Response response;
		if(!exchange(command,response) || !response.tlv(1) || (response.data[2]!=1 && response.data[2]!=2)){
			return fail();
		}
		present=response.data[2]==1;
		return true;
	}
	bool absent(std::uint32_t object){
		bool present=true;
		return exists(object,present) && !present;
	}
	bool publicPoint(std::uint32_t object,ElementPoint& point){
		Byte command[]={0x80,0x02,0x00,0x26,6,0x41,4,0,0,0,0,0};
		id(command+7,object);
		Response response;
		// ReadTypeで永続EC鍵ペアを確認した場合だけ公開点を取得する。
		const Byte type[]={0x41,1,1,0x42,1,1};
		if(!exchange(command,response) || response.size!=sizeof(type) ||
			!std::equal(type,type+sizeof(type),response.data.begin())){ return false; }
		command[3]=0;
		if(!exchange(command,response) || !response.tlv(point.size()) || response.data[2]!=4){ return false; }
		std::copy_n(response.data.begin()+2,point.size(),point.begin()); return true;
	}
	bool matches(const ElementHandle& handle,ElementEs256Verifier& verifier){
		ElementPoint point{};
		return allowed(handle.key) && publicPoint(handle.key.object,point) && point==handle.point && verifier.load(point);
	}
	template<class Guard> bool generate(const ElementKey& key,Guard guard,ElementPoint& out){
		out={};
		if(full_ || !allowed(key) || !absent(key.object)){ return fail(); }
		// WriteECKeyのTAG_3/4を送らず、NIST P-256鍵ペアを内部生成する。
		// 認証主体に署名・公開点・削除と保護通信必須を指定し、他の主体は全拒否する。
		Byte command[]={0x80,0x01,0x61,0x00,29,0x11,18,
			8,0,0,0,0,0x10,0x26,0,0,
			8,0,0,0,0,0x20,0,0,0,
			0x41,4,0,0,0,0,0x42,1,3};
		id(command+8,key.identity.principal); id(command+27,key.object);
		Response response; ElementPoint point{}; ElementEs256Verifier verifier;
		if(!guard() || !exchange(command,response) || response.size || !publicPoint(key.object,point) ||
			!verifier.load(point)){ return fail(); }
		out=point; return true;
	}
	template<class Guard> bool sign(const ElementHandle& handle,const ElementHash& digest,Guard guard,ElementSignature& out){
		out={}; ElementEs256Verifier verifier;
		if(!matches(handle,verifier)){ return fail(); }
		Byte command[49]={0x80,0x03,0x0c,0x09,43,0x41,4,0,0,0,0,0x42,1,0x21,0x43,32};
		id(command+7,handle.key.object);
		std::copy(digest.begin(),digest.end(),command+16);
		Response response;
		if(!guard() || !exchange(command,response) || response.size<10 || response.size>out.der.size()+2 ||
			!response.tlv(response.size-2)){ return fail(); }
		ElementSignature signature{}; signature.size=response.size-2;
		std::copy_n(response.data.begin()+2,signature.size,signature.der.begin());
		if(!verifier.verify(digest,signature)){ return fail(); }
		out=signature; return true;
	}
	template<class Guard> bool erase(const ElementHandle& handle,Guard guard){
		ElementEs256Verifier verifier;
		if(!matches(handle,verifier)){ return fail(); }
		Byte command[]={0x80,0x04,0x00,0x28,6,0x41,4,0,0,0,0};
		id(command+7,handle.key.object); Response response;
		if(!guard() || !exchange(command,response) || response.size || !absent(handle.key.object)){ return fail(); }
		return true;
	}
public:
	Se050P256(Wire& wire,const Se050Profile& profile):wire_(wire),profile_(profile){}
	Se050P256(const Se050P256&)=delete;
	Se050P256& operator=(const Se050P256&)=delete;
	bool probe(Se050Capacity& out){
		out={};
		if(attempted_){ return false; }
		attempted_=true;
		if(!profile_.identity.valid() || (profile_.identity.principal>>16)!=0x4b41 ||
			!(profile_.identity.principal&0xffffu) || profile_.session==decltype(profile_.session){} ||
			!profile_.version[0] || !(profile_.version[4]&2u)){ return fail(); }
		const Byte version[]={0x80,0x04,0x00,0x20,0x0b};
		const Byte memory[]={0x80,0x04,0x00,0x22,3,0x41,1,1,6};
		Response response;
		if(!exchange(version,response) || !response.tlv(profile_.version.size()) ||
			!std::equal(profile_.version.begin(),profile_.version.end(),response.data.begin()+2) ||
			!exchange(memory,response) || !response.tlv(2) || response.data[2]>=0x80){ return fail(); }
		const auto amount=static_cast<std::uint16_t>((response.data[2]<<8)|response.data[3]);
		out={amount,amount==0x7fff}; full_=!amount; ready_=true;
		return true;
	}
};
}

#pragma once
#include "../../keycore/auth/transport/anchor_client.hpp"

namespace {
constexpr Word Trials=Last+1;
struct Destination { Der ca; Pair client; AnchorPeer pin; };
struct Locations {
	Destination files,owner;
	Word scenario;
};
static_assert(sizeof(Locations)==3220,"two test destinations");
Word transit(Word slot,bool sending,Word count,Byte* buffer);
struct Bridge {
	const Word slot;
	int send(const Byte* p,std::size_t n){
		const auto k=static_cast<Word>(std::min<std::size_t>(512,n));
		Byte buf[512];
		std::copy_n(p,k,buf);
		return static_cast<int>(transit(slot,true,k,buf));
	}
	int receive(Byte* p,std::size_t n){
		return static_cast<int>(transit(slot,false,static_cast<Word>(std::min<std::size_t>(126,n)),p));
	}
};
struct Access {
	const AnchorScope scope;
	const AnchorPeer peer;
	bool active=true;
	bool operator()(const AnchorScope& target,const AnchorPeer& hash) const{
		return active && target==scope && hash==peer;
	}
};
struct Backing {
	Access grant;
	Bridge bio;
	Identity id;
	AnchorClient<Access,Bridge> channel;
	OwnerAnchor head{};
	Word reads=0,writes=0;
	Word* clock=nullptr;
	Word delay=0;
	void timing(Word* tick,Word cost){ clock=tick; delay=cost; }
	void roundTrip(){ if(clock){ *clock+=delay; } }
	Backing(const AnchorScope& scope,const Destination& d)
		:grant{scope,d.pin},bio{scope.object},channel(grant,bio,scope,d.pin,id.cert,id.ca){}
	void open(Destination& d,Random& rng,DeviceKeys& keys){
		Key key;
		std::copy_n(d.client.scalar,32,key.data());
		mbedtls_platform_zeroize(d.client.scalar,sizeof d.client.scalar);
		DeviceKeys::TlsImage sealed;
		const VaultDataBinding binding{grant.scope.device,0x4b430000u+grant.scope.object,grant.scope.generation};
		REQUIRE(keys.protect(sealed,binding,key,rng));
		key.clear();
		auto wrong=binding; wrong.record^=3;
		REQUIRE(!keys.recover(key,wrong,sealed));
		REQUIRE(keys.recover(key,binding,sealed));
		id.load(d.ca,d.client.certificate,key,rng);
		key.clear();
		REQUIRE(channel.open("keycore.test",id.key,mbedtls_ctr_drbg_random,&rng.ctx));
	}
	bool read(const AnchorRequest& request,AnchorReceipt& reply){
		if(!channel.read(request,reply)){ return false; }
		++reads;
		roundTrip();
		head=reply.current; return true;
	}
	template<class Guard> bool replace(const AnchorRequest& request,Guard guard,AnchorReceipt& reply){
		// 許可を求める往復と、その後に確定を確認する往復を別々に数える。
		if(!channel.replace(request,[&](){ roundTrip(); return guard(); },reply)){ return false; }
		roundTrip(); ++writes;
		head=reply.current; return true;
	}
	bool live() const{ return grant.active && !channel.stopped(); }
	void revoke(){ grant.active=false; channel.revoke(); }
};
}

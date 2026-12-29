#pragma once
#include "device_fixture.hpp"
#include "../keycore/platform/rp2350/large_vault.hpp"
#include <chrono>
#include <random>
#include <vector>

#define REQUIRE(x) do { if(!(x)){ std::cerr<<__LINE__<<": "<<#x<<'\n'; std::exit(1); } }while(false)
namespace large_fixture {
using namespace device_fixture;
namespace vd=keycore::rp2350::vault_directory;
using Word=std::uint32_t;
using S=VaultStatus;
using H=VaultHistory;
constexpr auto PageBytes=vd::Page,Sector=vd::Sector;
struct Storage {
	std::vector<Byte> data;
	std::array<unsigned,148> erases{};
	std::uint64_t pagesRead=0,pagesProgrammed=0;
	Storage():data(148*Sector,255){}
	Byte* at(unsigned block){ REQUIRE(block<148); return data.data()+Sector*block; }
	bool erased(unsigned block){
		auto* p=at(block);
		return std::all_of(p,p+Sector,[](Byte b){ return b==255; });
	}
};
struct Flash {
	Storage& store;
	unsigned reads=0,writes=0,eraseCount=0,cutPage=0,cutBytes=0,cutErase=0,cutRead=0,corrupt=0;
	bool interrupted=false;
	bool read(unsigned s,unsigned offset,Byte* out,std::size_t n){
		REQUIRE(!interrupted && n==PageBytes && offset%PageBytes==0 && offset<=Sector-PageBytes);
		if(++reads==cutRead){ interrupted=true; return false; }
		std::copy_n(store.at(s)+offset,n,out);
		++store.pagesRead;
		if(corrupt==reads){ out[33]^=1; }
		return true;
	}
	bool erase(unsigned s){
		REQUIRE(!interrupted);
		if(++eraseCount==cutErase){ interrupted=true; }
		std::fill_n(store.at(s),interrupted?cutBytes:Sector,255);
		++store.erases[s];
		return !interrupted;
	}
	bool program(unsigned s,unsigned offset,const Byte* p,std::size_t n){
		REQUIRE(!interrupted && n==PageBytes && offset%PageBytes==0 && offset<=Sector-PageBytes);
		if(++writes==cutPage){ interrupted=true; }
		auto* dest=store.at(s)+offset;
		++store.pagesProgrammed;
		for(unsigned i=0;i<(interrupted?cutBytes:n);++i){ REQUIRE(dest[i]==255); dest[i]=p[i]; }
		return !interrupted;
	}
};
struct Service {
	AnchorScope scope;
	OwnerAnchor head{};
	enum Response { Good, Lost, NotSent, Denied, Fail, Replaced };
	Response response=Good;
	unsigned writes=0,reads=0,limit=1000000;
	explicit Service(const Fixture& f):scope(f.scope()){}
	bool read(const AnchorRequest& request,AnchorReceipt& receipt){
		if(!(scope==request.scope)){ return false; }
		if(request.operation==AnchorOperation::Read){ ++reads; }
		receipt={request,head.revision?AnchorState::Active:AnchorState::Virgin,AnchorStatus::Read,head,limit-head.revision};
		return true;
	}
	template<class Guard> bool replace(const AnchorRequest& r,Guard authorize,AnchorReceipt& receipt){
		if(!read(r,receipt) || response==NotSent){ return false; }
		if(!(head==r.before) || response==Replaced){ receipt.status=AnchorStatus::Conflict; return true; }
		if(!authorize() || response==Denied){ receipt.status=AnchorStatus::Denied; return true; }
		if(response==Fail){ receipt.status=AnchorStatus::Failed; return true; }
		head=r.after;
		++writes;
		if(response==Lost){ return false; }
		receipt={r,AnchorState::Active,AnchorStatus::Saved,head,limit-head.revision};
		return true;
	}
};
struct Permit {
	AnchorId vault;
	Word version;
	unsigned target;
	unsigned calls=0,expire=0;
	bool granted=true,used=false,refuse=false,disconnect=false;
	bool operator()(){ return ++calls!=expire && granted; }
	bool bound(const AnchorId& want,Word g,unsigned id){ return want==vault && version==g && target==id && !used && granted; }
	bool consume(const AnchorId& want,Word g,unsigned id){
		if(!bound(want,g,id) || refuse){ return false; }
		used=true;
		if(disconnect){ granted=false; }
		return true;
	}
};
struct Rng {
	// 暗号用の実機乱数と区別する。中断後の再試行でも別のテスト系列を使う。
	std::mt19937 engine{std::random_device{}()};
	unsigned calls=0,fail=0;
	bool operator()(Byte* out,std::size_t n){
		if(++calls==fail){ return false; }
		for(std::size_t i=0;i<n;++i){ out[i]=static_cast<Byte>(engine()); }
		return true;
	}
};
inline AnchorId session(Rng& rng){ AnchorId id; REQUIRE(rng(id.data(),id.size())); return id; }
struct Trial {
	using Anchor=IndependentAnchor<Service>;
	using Vault=LargeVault<Flash,Anchor,Rng>;
	Fixture& f;
	Flash flash;
	Rng rng;
	Anchor anchor;
	Vault vault;
	Permit guard;
	Trial(Fixture& input,DeviceKeys& keys,Storage& data,Service& service)
		:f(input),flash{data},anchor(service,f.scope(),session(rng)),vault(flash,anchor,rng,keys,f.vault,f.scope()),
			guard{f.vault,0,0}{}
	Word version(){
		Word g=0;
		REQUIRE(vault.version(g,f.dek,guard)==S::Ok);
		return g;
	}
	S put(Word generation,unsigned id,const Key& secret,H h=H::Discard){
		const vd::Format::Records r{{{1,f.vault.data(),f.vault.size()},{2},{3,secret.data(),secret.size()},{4}}};
		return vault.put(generation,id,r,h,f.dek,guard);
	}
	S check(Word generation,unsigned id,const Key& expected){
		Permit p{f.vault,generation,id};
		bool delivered=false;
		const auto result=vault.use(generation,id,f.dek,p,[&](const Byte* clear,std::size_t n){
			REQUIRE(p.used && !delivered && n==expected.size() && !mbedtls_ct_memcmp(expected.data(),clear,n));
			delivered=true;
			return true;
		});
		REQUIRE(delivered==(result==S::Ok));
		return result;
	}
};
}

#pragma once
#include "../keycore/platform/rp2350/firmware_staging.hpp"

namespace {
using namespace keycore::rp2350;
using Staging=FirmwareStaging;
using Octet=std::uint8_t;
enum class Failure {
	None,Lease,Isolation,Initial,Read,Extra,NoView,Erase,Write,Flip,Tail,
	Disable,Revoke,Renumber,ChangedTarget,ChangeFloor,ChangeVersion,EarlierSequence,Final,Reenter
};

Pico2Role otherRole(Pico2Role role){
	switch(role){
	case Pico2Role::Minimal: return Pico2Role::Integrated;
	case Pico2Role::Integrated: return Pico2Role::Minimal;
	case Pico2Role::Sss44Left: return Pico2Role::Sss44RamLeft;
	case Pico2Role::Sss44RamLeft: return Pico2Role::Sss44Left;
	default: return {};
	}
}

// 同じ試験をホストとM33で実行する。領域の外は書けない。
struct Transfer {
	Octet* flash;
	const Octet* image;
	const std::size_t size;
	Pico2Target target;
	ReleaseAuthority issuer;
	Failure fail=Failure::None;
	std::size_t cut=0,operations=0,offset=0,observations=0,checks=0,deny=0;
	Staging receiver;
	const Octet* packet=nullptr;

	Transfer(Octet* bytes,const Octet* input,std::size_t n,const Pico2Target& device,const ReleaseAuthority& authority)
		:flash(bytes),image(input),size(n),target(device),issuer(authority){}
	void reset(){
		fail=Failure::None; cut=operations=offset=observations=checks=deny=0;
	}
	bool valid(){
		++checks;
		return checks!=deny && fail!=Failure::Lease && !(observations==2 && fail==Failure::Final);
	}
	bool observe(Pico2Target& device,ReleaseAuthority& authority){
		++observations;
		device=target; authority=issuer;
		if(observations==2){
			if(fail==Failure::Disable){ authority.enabled=false; }
			if(fail==Failure::Revoke){ device.revoked=2; }
			if(fail==Failure::Renumber){ ++authority.acceptedSequence; }
			if(fail==Failure::ChangedTarget){ ++device.board; }
			if(fail==Failure::ChangeFloor){ ++device.floor.minimum; }
			if(fail==Failure::ChangeVersion){ --device.installedVersion; }
			if(fail==Failure::EarlierSequence){ --authority.acceptedSequence; }
		}
		return fail!=Failure::Initial;
	}
	bool isolated(std::size_t n) const{ return n==Staging::Capacity && fail!=Failure::Isolation; }
	bool erase(std::size_t off){
		CHECK(off==operations*Staging::Sector && off<=Staging::Capacity-Staging::Sector);
		const bool interrupted=++operations==cut;
		std::fill_n(flash+off,interrupted?131:Staging::Sector,0xff);
		if(fail==Failure::Erase){ flash[off+Staging::Sector-1]=0; }
		return !interrupted;
	}
	bool program(std::size_t off,const Staging::Block& page){
		CHECK(off%Staging::Page==0 && off<=Staging::Capacity-Staging::Page);
		CHECK(operations==Staging::Capacity/Staging::Sector+off/Staging::Page && off<size);
		const bool interrupted=++operations==cut;
		for(std::size_t i=0;i<(interrupted?119:Staging::Page);++i){ flash[off+i]&=page[i]; }
		if(fail==Failure::Write){ flash[off]^=1; }
		return !interrupted;
	}
	const Octet* view() const{ return fail==Failure::NoView?nullptr:flash; }
	bool read(std::size_t off,Staging::Block& page,std::size_t n){
		CHECK(n && n<=page.size() && off==offset && off<size && n<=size-off);
		if(fail==Failure::Reenter && !off){
			VerifiedRelease nested;
			CHECK(!receiver.receive(*this,*this,*this,packet,ReleaseManifest::Size,nested));
			CHECK(nested==VerifiedRelease{});
		}
		if(fail==Failure::Read && off+n==size){ return false; }
		page.fill(0x55);
		std::copy_n(image+off,n,page.begin());
		offset+=n;
		return true;
	}
	bool done(std::size_t n){
		CHECK(offset==size && n==size);
		if(fail==Failure::Flip){ flash[1024]^=1; }
		if(fail==Failure::Tail){ flash[Staging::Capacity-1]=0; }
		return fail!=Failure::Extra;
	}
	bool receive(const Octet* data,const VerifiedRelease& expected){
		packet=data;
		auto result=expected;
		const bool accepted=receiver.receive(*this,*this,*this,packet,ReleaseManifest::Size,result);
		if(!accepted){ CHECK(result==VerifiedRelease{}); return false; }
		CHECK(result==expected && offset==size && observations==2);
		CHECK(operations==Staging::Capacity/Staging::Sector+(size+Staging::Page-1)/Staging::Page);
		CHECK(std::equal(image,image+size,flash));
		CHECK(std::all_of(flash+size,flash+Staging::Capacity,[](Octet b){ return b==0xff; }));
		return true;
	}
};
}

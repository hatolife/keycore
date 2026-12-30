#pragma once
#include "firmware_staging.hpp"
#include "boot_medium.hpp"
#include <new>

namespace rollback_test {
using namespace boot_test;
using Manifest=ReleaseManifest;
struct Sample {
	const Byte* packet;
	std::size_t size;
	const Byte* readback=nullptr;
	const Byte* image() const{ return readback?readback:packet+Manifest::Size; }
	bool verify(const Pico2Target& device,const ReleaseAuthority& issuer,VerifiedRelease& out) const{
		const bool ok=Manifest::verify(image(),size,packet,Manifest::Size,device,issuer,out);
		if(!ok){ CHECK(out==VerifiedRelease{}); }
		return ok;
	}
	bool installed(const Pico2Target& device,const ReleaseAuthority& issuer,const VerifiedRelease& release) const{
		return Manifest::recheckInstalled(image(),size,packet,Manifest::Size,device,issuer,release);
	}
};
struct Bundle {
	Pico2Target device;
	ReleaseAuthority issuer;
	Sample old{},next{};
	Bundle(const Byte* fixture,std::size_t length,Pico2Role role){
		const bool fg=role==Pico2Role::Sss44Left || role==Pico2Role::Sss44RamLeft;
		const std::size_t n=8192+256+20+(fg?216:180)+288;
		CHECK(length==128+2*(Manifest::Size+n));
		device={fg?0x46473136u:0x50494332u,role,0x90010,{},3,0,{23,48}};
		std::copy_n(fixture,64,issuer.point.begin());
		issuer.generation=4; issuer.acceptedSequence=37; issuer.enabled=true;
		std::copy_n(fixture+64,32,device.keys[0].begin());
		std::copy_n(fixture+96,32,device.keys[1].begin());
		old={fixture+128,n};
		next={old.image()+n,n};
	}
};

#ifdef KEYCORE_TEST_ROLLBACK
inline BootInspection inspect(const BootProfile& profile,const Sample& data,const VerifiedRelease& release,
		Byte index,bool next){
	// 本体を読戻した内容を、署名検証結果とは別に測定する。ROMでの実行を表さない。
	BankImage bank;
	bank.slot=index;
	bank.version=next?0x90011:0x90010;
	bank.rollback=next?25:23;
	CHECK(!mbedtls_sha256(data.image(),data.size,bank.hash.data(),0));
	const Byte mask=next?2:1;
	BootInspection proof{Result::Verified,profile.board,profile.role,profile.layout,bank,mask,release};
	BootReceipt out;
	CHECK(proof.read(profile,index,{23,48},out) && out.bank==bank && out.sequence==(next?38u:37u));
	return proof;
}
inline void journal(const Bundle& test,const TestKey& key,const VerifiedRelease& old,const VerifiedRelease& next){
	alignas(Rig) static Byte storage[sizeof(Rig)];
	for(Byte slot:{0,1}){
		for(unsigned mode=0;mode<4;++mode){
			auto& rig=*new(storage) Rig(key,slot);
			rig.policy.board=test.device.board; rig.policy.role=test.device.role; rig.policy.bits=48;
			rig.monitor.policy=rig.policy;
			rig.monitor.evidence.floor=test.device.floor;
			rig.old()=inspect(rig.policy,test.old,old,rig.a,false);
			rig.next()=inspect(rig.policy,test.next,next,rig.b,true);
			if(mode==0){
				advance(rig);
			}else{
				rig.prepare();
				if(mode==1){
					CHECK(rig.select().action==Action::TryOnce);
					rig.run(true);
					CHECK(!rig.act(Check::Authorize));
					rig.booting();
				}else if(mode==2){
					rig.channel.cut=Channel::Cut::After;
					CHECK(rig.select().action==Action::Stop);
					rig.channel.cut=Channel::Cut::None;
				}else{
					rig.next().result=Result::Rejected;
				}
				auto choice=rig.select();
				CHECK(choice.action==Action::Current && choice.bank==rig.old().rom);
				rig.run();
				rig.next().result=Result::Verified;
				CHECK(rig.act(Check::Authorize) && !rig.act(Check::Prepare));
			}
			rig.~Rig();
			mbedtls_platform_zeroize(storage,sizeof(storage));
		}
	}
}
inline void exercise(const Bundle& t,const TestKey& key,Byte* flash){
	auto device=t.device;
	auto issuer=t.issuer;
	VerifiedRelease old,next,out;
	--device.installedVersion; --device.floor.minimum; --issuer.acceptedSequence;
	CHECK(t.old.verify(device,issuer,old));
	device=t.device; issuer=t.issuer;
	CHECK(t.old.installed(device,issuer,old) && !t.old.verify(device,issuer,out));
	CHECK(t.next.verify(device,issuer,next) && !t.next.installed(device,issuer,next));
	CHECK(next.firmware.rollback==25 && next.firmware.rollbackBits==48);
	device.role=otherRole(t.device.role);
	CHECK(!t.next.verify(device,issuer,out) && !t.old.installed(device,issuer,old));
	device=t.device;
	Transfer tx(flash,t.next.image(),t.next.size,device,issuer);
	for(auto fault:{Failure::ChangeFloor,Failure::ChangeVersion,Failure::EarlierSequence,Failure::Flip,Failure::Revoke}){
		tx.reset(); tx.fail=fault;
		CHECK(!tx.receive(t.next.packet,next) && tx.operations && tx.observations==2);
	}
	for(auto floor:{RollbackFloor{},RollbackFloor{0,48},RollbackFloor{23,24},RollbackFloor{23,72},
			RollbackFloor{25,48},RollbackFloor{48,48}}){
		tx.reset(); tx.target.floor=floor;
		CHECK(!tx.receive(t.next.packet,next) && !tx.operations);
	}
	tx.reset(); tx.target=device;
	CHECK(tx.receive(t.next.packet,next));
	CHECK(Manifest::recheck(flash,t.next.size,t.next.packet,Manifest::Size,device,issuer,next));
	// 起動記録は検査済みの旧版と、受信後に読み直した新版で開始する。
	Bundle staged=t;
	staged.next.readback=flash;
	CHECK(staged.next.verify(device,issuer,out) && out==next);
	journal(staged,key,old,next);
	device.floor.minimum=25; device.installedVersion=0x90011; ++issuer.acceptedSequence;
	auto read=[&](){ return Manifest::recheckInstalled(flash,t.next.size,t.next.packet,Manifest::Size,device,issuer,next); };
	CHECK(read() && !t.next.verify(device,issuer,out) && !t.old.installed(device,issuer,old));
	flash[1024]^=1; CHECK(!read()); flash[1024]^=1;
	device.revoked=2; CHECK(!read()); device.revoked=0;
	issuer.revoked=true; CHECK(!read()); issuer.revoked=false;
	++device.installedVersion; CHECK(!read()); --device.installedVersion;
	--device.floor.minimum; CHECK(!read()); ++device.floor.minimum;
	--issuer.acceptedSequence; CHECK(!read()); issuer.acceptedSequence+=2; CHECK(!read()); --issuer.acceptedSequence;
	++next.firmware.rollbackBits; CHECK(!read()); --next.firmware.rollbackBits;
	next.statement[0]^=1; CHECK(!read()); next.statement[0]^=1;
	CHECK(read());
}
#endif
}

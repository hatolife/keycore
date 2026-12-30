#pragma once
#include "../keycore/platform/rp2350/firmware_journal.hpp"
#include <mbedtls/md.h>

namespace boot_test {
using namespace keycore;
using namespace keycore::rp2350;
using Byte=std::uint8_t;
using Word=std::uint32_t;
using Check=BootCheck;
using Result=BootInspection::Result;
using Action=BootAction;
using Phase=BootPhase;
using Page=std::array<Byte,256>;
using TestKey=std::array<Byte,32>;
using Selection=BootSelection;

// 0093。試験用の独立した鍵で個体・世代・用途・対象を含めたMACを取る。製品の鍵導出ではない。
struct Auth {
	AnchorScope scope;
	TestKey key;
	bool active=true;
	unsigned calls=0,fault=0;
	bool bound(const AnchorScope& s) const{ return active && s==scope && scope.purpose==AnchorPurpose::Firmware; }
	bool mac(const Byte* data,std::size_t n,Byte* out){
		CHECK(data && out && n==224);
		if(!active || ++calls==fault){ return false; }
		std::array<Byte,45+224> bytes{{'K','C','B','M',static_cast<Byte>(scope.purpose)}};
		std::copy(scope.device.begin(),scope.device.end(),bytes.begin()+5);
		std::copy(scope.key.begin(),scope.key.end(),bytes.begin()+21);
		vault_data_detail::put32(bytes.data()+37,scope.generation);
		vault_data_detail::put32(bytes.data()+41,scope.object);
		std::copy_n(data,n,bytes.data()+45);
		const auto* md=mbedtls_md_info_from_type(MBEDTLS_MD_SHA256);
		return md && !mbedtls_md_hmac(md,key.data(),key.size(),bytes.data(),bytes.size(),out);
	}
};
struct Flash {
	std::array<Page,2> sectors{};
	unsigned operations=0,cut=0,partial=0,reads=0,failRead=0;
	bool read(unsigned index,std::size_t offset,Byte* out,std::size_t n){
		CHECK(index<2 && !offset && n==256);
		if(++reads==failRead){ return false; }
		std::copy_n(sectors[index].begin(),n,out); return true;
	}
	bool erase(unsigned index){
		CHECK(index<2);
		const bool stop=++operations==cut;
		std::fill_n(sectors[index].begin(),stop?partial:256,255);
		return !stop;
	}
	bool program(unsigned index,std::size_t offset,const Byte* in,std::size_t n){
		CHECK(index<2 && !offset && n==256);
		const bool stop=++operations==cut;
		for(unsigned i=0;i<(stop?partial:256);++i){
			CHECK(sectors[index][i]==255);
			sectors[index][i]=in[i];
		}
		return !stop;
	}
};
// アンカーはローカルの2ページと別の状態を保持する。確定直後の応答消失を区別する。
struct Channel {
	AnchorScope scope;
	OwnerAnchor head{};
	Word remaining=500;
	enum class Cut { None, Before, After, Conflict };
	Cut cut=Cut::None;
	unsigned reads=0,failRead=0;
	bool read(const AnchorRequest& r,AnchorReceipt& out){
		if(!(scope==r.scope) || ++reads==failRead){ return false; }
		out={r,head.revision?AnchorState::Active:AnchorState::Virgin,AnchorStatus::Read,head,remaining};
		return true;
	}
	template<class Guard> bool replace(const AnchorRequest& r,Guard guard,AnchorReceipt& out){
		if(!(scope==r.scope) || cut==Cut::Before || !remaining || !(head==r.before)){ return false; }
		if(cut==Cut::Conflict){
			++head.revision; head.tag[2]^=1; --remaining;
			out={r,AnchorState::Active,AnchorStatus::Conflict,head,remaining};
			return true;
		}
		if(!guard()){ return false; }
		head=r.after; --remaining;
		out={r,AnchorState::Active,AnchorStatus::Saved,head,remaining};
		return cut!=Cut::After;
	}
};
struct Monitor {
	BootProfile policy;
	BootObservation evidence{};
	Check operation{};
	unsigned checks=0,deny=0;
	bool granted=true;
	bool observe(Check request,const BootProfile& p,BootObservation& out){
		if(!granted || request!=operation || !(p.scope==policy.scope) || p.board!=policy.board ||
			p.role!=policy.role || p.layout!=policy.layout || p.bits!=policy.bits){ return false; }
		out=evidence;
		return true;
	}
	bool current(Check request,const BootProfile&,const BootObservation& snapshot){
		// 模擬の排他区間内で、監視を失った回だけ失敗させる。
		return ++checks!=deny && granted && request==operation && snapshot.floor.minimum==evidence.floor.minimum;
	}
};
using Journal=FirmwareJournal<Flash,Auth,Channel,Monitor>;
inline AnchorId session(){
	static Word serial=0;
	AnchorId id{};
	CHECK(serial!=UINT32_MAX);
	vault_data_detail::put32(id.data(),++serial);
	return id;
}
inline BootProfile profile(){
	return {{{{1}},{{2}},9,0x4b43424a,AnchorPurpose::Firmware},{{3}},0x50494332,Pico2Role::Integrated,72};
}
inline BootInspection image(const BootProfile& p,Byte slot,Byte generation){
	BankImage rom{{{generation}},Word(90)+generation,static_cast<std::uint16_t>(21+2*generation),slot};
	const Byte bit=generation==1?1:4;
	VerifiedRelease release{{rom.hash,rom.version,bit,rom.rollback,p.bits},{{Byte(generation+7)}},Word(3)+generation,Word(50)+generation};
	return {Result::Verified,p.board,p.role,p.layout,rom,bit,release};
}
struct Rig {
	BootProfile policy=profile();
	Auth auth;
	Flash flash;
	Channel channel;
	Monitor monitor;
	Byte a=0,b=1;
	AnchorId ticket{};
	explicit Rig(const TestKey& key,Byte slot=0)
		:auth{policy.scope,key},channel{policy.scope},monitor{policy},a(slot),b(1-slot){
		auto& data=monitor.evidence;
		data.isolation=Isolation::Result::Match;
		data.floor={23,policy.bits};
		data.slots[a]=image(policy,a,1); data.slots[b]=image(policy,b,2);
	}
	BootInspection& old(){ return monitor.evidence.slots[a]; }
	BootInspection& next(){ return monitor.evidence.slots[b]; }
	void booting(){
		auto& data=monitor.evidence;
		data.running={}; data.launched={}; data.selfTest=false;
	}
	void run(bool trial=false){
		auto& data=monitor.evidence;
		data.running=trial?next().rom:old().rom;
		data.launched=trial?ticket:AnchorId{};
		data.selfTest=true;
	}
	bool act(Check op){
		monitor.operation=op;
		Journal journal(flash,auth,channel,monitor,policy,session());
		switch(op){
		case Check::Commission:return journal.commission();
		case Check::Prepare:return journal.prepare();
		case Check::Confirm:return journal.confirm();
		case Check::Authorize:{
			DeviceBoot out;
			const bool ok=journal.authorize(out);
			CHECK(ok==out.ready() && (ok?out.running==monitor.evidence.running:out.running==BankImage{}));
			return ok;
		}
		default: CHECK(false); return false;
		}
	}
	Selection select(){
		monitor.operation=Check::Select;
		Journal journal(flash,auth,channel,monitor,policy,session());
		const auto plan=journal.select();
		CHECK((plan.action==Action::TryOnce)==(plan.trial!=AnchorId{}));
		if(plan.action==Action::TryOnce){ ticket=plan.trial; }
		if(plan.action==Action::Stop || plan.action==Action::ResolveFloor){ CHECK(plan.bank==BankImage{}); }
		CHECK(journal.select().action==Action::Stop && !journal.prepare() && !journal.confirm());
		return plan;
	}
	void start(){
		run();
		CHECK(act(Check::Commission) && channel.head.revision==1 && act(Check::Authorize));
		CHECK(!act(Check::Commission));
	}
	void prepare(){
		start(); CHECK(act(Check::Prepare) && channel.head.revision==2 && !act(Check::Authorize)); booting();
	}
	void trial(){
		prepare();
		const auto choice=select();
		CHECK(choice.action==Action::TryOnce && choice.bank==next().rom && channel.head.revision==3);
		run(true);
		CHECK(!act(Check::Authorize));
	}
	void confirm(){
		trial(); CHECK(act(Check::Confirm) && channel.head.revision==4 && !act(Check::Authorize));
		booting();
	}
};
inline void advance(Rig& rig){
	rig.confirm();
	CHECK(rig.select().action==Action::ResolveFloor);
	rig.monitor.evidence.floor.minimum=24;
	CHECK(rig.select().action==Action::ResolveFloor);
	rig.monitor.evidence.floor.minimum=25;
	const auto stable=rig.select();
	CHECK(stable.action==Action::Current && stable.bank==rig.next().rom && rig.channel.head.revision==5);
	rig.run(true); CHECK(!rig.act(Check::Authorize));
	rig.monitor.evidence.launched={};
	CHECK(rig.act(Check::Authorize));
}
inline void fallback(Rig& rig){
	rig.trial();
	rig.booting();
	const auto stable=rig.select();
	CHECK(stable.action==Action::Current && stable.bank==rig.old().rom && rig.channel.head.revision==4);
	rig.run();
	CHECK(rig.act(Check::Authorize) && !rig.act(Check::Prepare));
	++rig.next().release.sequence;
	--rig.next().release.generation;
	CHECK(!rig.act(Check::Prepare));
	++rig.next().release.generation;
	CHECK(rig.act(Check::Prepare));
}
}

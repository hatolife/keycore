#pragma once
#include "element_store.hpp"
#include "se050_applet.hpp"
#include "se050_t1_peer.hpp"

namespace {
// 実チップの通信認証オブジェクトを変更しない。別の管理経路で新旧主体を管理する場合の模擬試験。
struct Change {
	using Step=ElementStep;
	using Phase=ElementChange;
	using Record=Se050Registration;
	const AnchorScope scope;
	DeviceKeys keys;
	Control control;
	Source source;
	Nonces nonce;
	Protection auth;
	ElementFlash flash;
	ElementChannel remote;
	Record next;
	bool enabled=true,retired=true,visible=false,badChip=false,badKey=false;
	unsigned session=0,transfers=0,revoke=0,checks=0;
	Step step=Step::Prepare;
	explicit Change(const Byte* input):scope(elementScope(input)),auth(keys,scope,nonce){
		CHECK(startDevice(input,keys,control));
		auto identity=control.registration.identity;
		++identity.principal; ++identity.epoch;
		next=seal(identity,source.secret.data());
		Registry reg(flash,auth,remote,scope,freshSession(),old().identity);
		CHECK(reg.enroll(old(),[&](const Record& r){ return control.current(r); }));
	}
	AnchorId freshSession(){
		AnchorId id{};
		vault_data_detail::put32(id.data(),++session);
		return id;
	}
	const Record& old() const{ return control.registration; }
	const Record& primary() const{ return remote.head.revision<3?old():next; }
	Record seal(const ElementIdentity& id,const Byte* secret){
		SecretBuffer<16> key;
		std::copy_n(secret,16,key.data());
		Record r;
		CHECK(Link::protect(keys,r,id,profile().version,key,nonce));
		return r;
	}
	bool operator()(Step requested,const Record& a,const Record& b){
		return enabled && step==requested && a==old() && b==next && (step!=Step::Finish || retired);
	}
	static bool rng(Byte* out,std::size_t n){
		CHECK(n==24);
		const auto random=fresh(n);
		std::copy_n(random.data(),n,out); return true;
	}
	// 毎回別のインスタンスと電源区間で開き直し、台帳だけから試行の対象を選ぶ。
	bool run(Step action){
		Registry reg(flash,auth,remote,scope,freshSession(),primary().identity);
		CHECK(reg.open());
		step=action; transfers=checks=0;
		if(action==Step::Prepare){ return reg.prepareReplacement(next,*this); }
		Peer port;
		Applet app(source);
		app.principal=next.identity.principal;
		app.oldVisible=visible; app.wrongChip=badChip;
		if(badKey){ app.secret[0]^=1; }
		port.selected=profile().version;
		port.session=[&](const Bytes& request){
			std::uint32_t id=1;
			CHECK(reg.phase()==Phase::Blocked && !reg.nextObject(id) && !id && !reg.prepareReplacement(next,*this));
			++app.transfers;
			auto response=app.evaluate(request);
			if(app.transfers==revoke){ enabled=false; }
			return response;
		};
		Se050T1Element<Peer> access(port);
		const auto result=reg.advance(action,access,*this,rng);
		transfers=app.transfers; checks=app.oldChecks;
		CHECK(port.halted && !port.ena && !app.wire.generateCount && !app.wire.signCount && !app.wire.deleteCount);
		if(result){
			CHECK(transfers==(action==Step::Activate?6u:7u) && checks==(action==Step::Activate?0u:1u));
		}
		return result;
	}
	void reopen(unsigned revision){
		CHECK(remote.head.revision==revision);
		Registry wrong(flash,auth,remote,scope,freshSession(),revision<3?next.identity:old().identity);
		CHECK(!wrong.open() && wrong.phase()==Phase::Blocked);
		Registry reg(flash,auth,remote,scope,freshSession(),primary().identity);
		CHECK(reg.open());
		const Phase expected=revision==2?Phase::Proving:revision==3?Phase::Retiring:Phase::Active;
		CHECK(reg.phase()==expected);
		std::uint32_t id=1;
		if(expected==Phase::Active){
			CHECK(reg.nextObject(id) && id==credential().object);
		}else{
			CHECK(!reg.nextObject(id) && !id);
			Peer port;
			Se050T1Element<Peer> access(port);
			auto stop=[](Byte*,std::size_t){ CHECK(false); return false; };
			Control monitor{primary(),true};
			CHECK(!reg.evaluate(access,monitor,stop,[](auto&){ CHECK(false); return false; }) && !port.frames);
		}
	}
	void verify(){
		Registry reg(flash,auth,remote,scope,freshSession(),next.identity);
		CHECK(reg.open() && reg.phase()==Phase::Active);
		Peer port;
		port.selected=profile().version;
		Applet app(source);
		app.principal=next.identity.principal;
		port.session=[&](const Bytes& request){ ++app.transfers; return app.evaluate(request); };
		Se050T1Element<Peer> access(port);
		auto probe=[&](auto& driver){
			Se050Capacity capacity;
			CHECK(reg.phase()==Phase::Blocked && !reg.prepareReplacement(next,*this));
			return driver.probe(capacity);
		};
		CHECK(!reg.evaluate(access,control,rng,probe) && !port.frames);
		Control current{next,true};
		CHECK(reg.evaluate(access,current,rng,probe) && app.transfers==6 && !app.oldChecks);
	}
};
using Stage=ElementStep;
void changeKeys(const Byte* input){
	Change change(input);
	change.reopen(1);
	const auto a=change.flash;
	using S=Stage;
	CHECK(!change.run(S::Activate) && !change.transfers && !change.run(S::Finish) && !change.transfers);
	const auto original=change.next;
	// 別の封印に同じ鍵を入れた場合も拒否する。
	change.next=change.seal(original.identity,input+SealedBytes);
	CHECK(!change.run(S::Prepare));
	for(unsigned i=0;i<8;++i){
		change.next=original;
		auto& r=change.next;
		switch(i){
		case 0:++r.identity.board[0]; break;
		case 1:++r.identity.chip[0]; break;
		case 2:--r.identity.epoch; break;
		case 3:++r.identity.epoch; break;
		case 4:--r.identity.principal; break;
		case 5:++r.identity.principal; break;
		case 6:++r.version[1]; break;
		case 7:r.image.bytes.back()^=1; break;
		}
		CHECK(!change.run(S::Prepare));
	}
	change.next=original;
	CHECK(change.flash.operations==7 && change.run(S::Prepare));
	change.reopen(2);
	const auto b=change.flash;
	CHECK(!change.run(S::Prepare) && !change.run(S::Finish) && !change.transfers);
	change.badKey=true;
	CHECK(!change.run(S::Activate) && change.transfers==2);
	change.badKey=false; change.badChip=true;
	CHECK(!change.run(S::Activate) && change.transfers==4);
	change.badChip=false;
	CHECK(change.run(S::Activate));
	change.reopen(3);
	const auto c=change.flash;
	CHECK(!change.run(S::Prepare) && !change.run(S::Activate) && !change.transfers);
	change.retired=false;
	CHECK(!change.run(S::Finish) && !change.transfers);
	change.retired=true; change.visible=true;
	CHECK(!change.run(S::Finish) && change.checks==1);
	change.visible=false;
	CHECK(change.run(S::Finish));
	change.reopen(4);
	CHECK(!change.run(S::Finish) && !change.transfers);
	change.verify();
	for(const auto* stale:{&a,&b,&c}){
		change.flash=*stale;
		for(const auto& who:{change.old().identity,change.next.identity}){
			Registry reg(change.flash,change.auth,change.remote,change.scope,change.freshSession(),who);
			CHECK(!reg.open());
		}
	}
}
}

namespace {
void changeInterrupted(const Byte* input){
	const Stage stages[]={Stage::Prepare,Stage::Activate,Stage::Finish};
	unsigned losses=0,revocations=0;
	for(unsigned position=0;position<3;++position){
		const auto action=stages[position];
		const unsigned before=position+1;
		auto start=[&](Change& x){
			for(unsigned i=0;i<position;++i){ CHECK(x.run(stages[i])); }
			x.reopen(before);
		};
		auto recover=[&](Change& x,unsigned version){
			x.reopen(version);
			for(unsigned i=version-1;i<3;++i){ CHECK(x.run(stages[i])); }
			x.reopen(4);
		};
		for(unsigned fault=1;fault<=7;++fault){
			Change x(input); start(x);
			x.flash.cut=x.flash.operations+fault;
			CHECK(!x.run(action) && x.flash.operations==x.flash.cut);
			recover(x,before);
		}
		for(bool committed:{false,true}){
			Change x(input); start(x);
			(committed?x.remote.after:x.remote.before)=before+1;
			CHECK(!x.run(action));
			x.remote.after=x.remote.before=0;
			recover(x,before+committed);
			++losses;
		}
		{
			Change x(input); start(x);
			x.remote.revoke=&x.enabled; x.remote.revokeAt=before+1;
			CHECK(!x.run(action) && !x.enabled);
			x.enabled=true; x.remote.revoke=nullptr;
			recover(x,before); ++revocations;
		}
		{
			Change x(input); start(x);
			const auto count=x.flash.operations;
			x.remote.remaining=3-position;
			CHECK(!x.run(action) && !x.transfers && x.flash.operations==count);
			x.reopen(before);
		}
		{
			Change x(input); start(x);
			x.enabled=false;
			CHECK(!x.run(action) && !x.transfers);
			x.enabled=true;
			x.nonce.deny=x.nonce.calls+1;
			CHECK(!x.run(action));
			recover(x,before);
		}
		const unsigned commands=position==0?0:position==1?6:7;
		for(unsigned i=1;i<=commands;++i){
			Change x(input); start(x);
			x.revoke=i;
			CHECK(!x.run(action) && x.transfers==i && !x.enabled);
			x.revoke=0; x.enabled=true;
			recover(x,before); ++revocations;
		}
	}
	CHECK(losses==6 && revocations==16);
	std::cout<<"AESKey change: 3 steps, 21 flash cuts, 6 CAS losses, 16 revocations, restart and retirement PASS\n";
}
}

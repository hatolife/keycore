#include "manager_owner_anchored_log.hpp"
#include "../keyboards/ss44/fido_presence_anchored_store.hpp"
#include "../keyboards/ss44/manager_fido_presence.hpp"
#ifdef KEYCORE_VAULT_TEST_MBEDTLS
#include <mbedtls/md.h>
#else
#include <openssl/hmac.h>
#endif
#include <cstdlib>
#include <iostream>
using namespace keycore;
#define CHECK(x) do { if(!(x)){ std::cerr<<__LINE__<<": "<<#x<<'\n'; std::exit(1); } }while(false)
struct Auth {
	std::array<unsigned char,32> key{};
#ifdef KEYCORE_VAULT_TEST_MBEDTLS
	bool mac(const std::uint8_t* p,std::size_t n,std::uint8_t* out){ const auto* md=mbedtls_md_info_from_type(MBEDTLS_MD_SHA256); return md && mbedtls_md_hmac(md,key.data(),key.size(),p,n,out)==0; }
#else
	bool mac(const std::uint8_t* p,std::size_t n,std::uint8_t* out){ unsigned len=0; return HMAC(EVP_sha256(),key.data(),static_cast<int>(key.size()),p,n,out,&len) && len==32; }
#endif
};
struct Flash {
	std::array<std::array<std::uint8_t,512>,2> bytes;
	std::size_t budget=1024; bool eraseFail=false;
	int readFaultSlot=-1; std::size_t readFaultOffset=512; bool readFaultCorrupt=false;
	Flash(){ for(auto& b:bytes){ b.fill(0xff); } }
	bool read(unsigned slot,std::size_t off,std::uint8_t* out,std::size_t n){ if(slot>=2 || off+n>512 || n!=256 || off%256){ return false; } std::copy_n(bytes[slot].data()+off,n,out); if(static_cast<int>(slot)==readFaultSlot && readFaultOffset>=off && readFaultOffset-off<n){ if(!readFaultCorrupt){ return false; } out[readFaultOffset-off]^=1; } return true; }
	bool erase(unsigned slot){ if(slot>=2){ return false; } if(eraseFail){ bytes[slot][0]=0xff; return false; } bytes[slot].fill(0xff); return true; }
	bool program(unsigned slot,std::size_t off,const std::uint8_t* p,std::size_t n){
		if(slot>=2 || off+n>512 || n!=256 || off%256){ return false; }
		for(std::size_t i=0;i<n;++i){ if(!budget || (bytes[slot][off+i]&p[i])!=p[i]){ return false; } --budget; bytes[slot][off+i]&=p[i]; } return true;
	}
};
struct Anchor {
	OwnerAnchor current{}; OwnerAnchorWrite result=OwnerAnchorWrite::Saved; bool readable=true, uncertainSaved=false;
	bool load(OwnerAnchor& out){ if(!readable){ return false; } out=current; return true; }
	template<class Guard> OwnerAnchorWrite replace(const OwnerAnchor& before,const OwnerAnchor& after,Guard guard){
		if(!(before==current)){ return OwnerAnchorWrite::Conflict; }
		if(!guard()){ return OwnerAnchorWrite::Denied; }
		if(result==OwnerAnchorWrite::Saved || (result==OwnerAnchorWrite::Uncertain && uncertainSaved)){ current=after; }
		return result;
	}
};
using Log=ManagerOwnerAnchoredLog<252,256,Flash,Auth,Anchor>;
using S=OwnerLogState; using W=OwnerLogWrite;
void testLog(){
	Auth auth; auth.key.fill(0x42); Flash flash; Anchor anchor; Log log(flash,auth,anchor);
	Log::Payload a{},b{},c{},out{}; a.fill(1); b.fill(2); c.fill(3); auto yes=[](){ return true; };
	CHECK(Log::recordBytes()==512 && log.load(out)==S::Empty);
	CHECK(log.append(nullptr,a,yes)==W::Saved && log.load(out)==S::Ready && out==a);
	CHECK(log.append(&a,b,yes)==W::Saved && anchor.current.revision==2);
	flash.budget=512; const auto baseline=flash; const auto saved=anchor;
	for(std::size_t cut=0;cut<=512;++cut){
		Flash f=baseline; Anchor h=saved; f.budget=cut; Log writer(f,auth,h); const auto result=writer.append(&b,c,yes); Log reboot(f,auth,h);
		if(cut==512){ CHECK(result==W::Saved && reboot.load(out)==S::Ready && out==c); }
		else { CHECK(result==W::Failed && reboot.load(out)==S::Ready && out==b && h.current==saved.current); }
	}
	// 非現用領域の読戻し失敗・全バイトの不一致ではアンカーを更新しない。
	for(bool corrupt:{false,true}){
		for(std::size_t i=0;i<512;i+=(corrupt?1:256)){
			Flash f=baseline; Anchor h=saved; f.readFaultSlot=0; f.readFaultOffset=i; f.readFaultCorrupt=corrupt; Log writer(f,auth,h);
			CHECK(writer.append(&b,c,yes)==W::Failed && h.current==saved.current);
			Log reboot(f,auth,h); CHECK(reboot.load(out)==S::Ready && out==b);
		}
	}
	for(unsigned fail=1;fail<=5;++fail){ Flash f=baseline; Anchor h=saved; Log writer(f,auth,h); unsigned count=0; CHECK(writer.append(&b,c,[&](){ return ++count!=fail; })==W::Denied); Log reboot(f,auth,h); CHECK(reboot.load(out)==S::Ready && out==b); }
	{ Flash f=baseline; Anchor h=saved; f.eraseFail=true; Log writer(f,auth,h); CHECK(writer.append(&b,c,yes)==W::Failed && writer.load(out)==S::Ready && out==b); }
	for(bool committed:{false,true}){ Flash f=baseline; Anchor h=saved; h.result=OwnerAnchorWrite::Uncertain; h.uncertainSaved=committed; Log writer(f,auth,h); CHECK(writer.append(&b,c,yes)==W::Uncertain && writer.load(out)==S::Fault); Log reboot(f,auth,h); CHECK(reboot.load(out)==S::Ready && out==(committed?c:b)); }
	for(std::size_t i=0;i<512;++i){ Flash f=baseline; Anchor h=saved; f.bytes[1][i]^=1; Log reboot(f,auth,h); out=c; CHECK(reboot.load(out)==S::Fault && out==c); }
	{ Flash f=baseline; Anchor h=saved; f.bytes[1].fill(0xff); Log reboot(f,auth,h); CHECK(reboot.load(out)==S::Fault); }
	{ Flash f=baseline; Anchor h=saved; h.readable=false; Log reboot(f,auth,h); CHECK(reboot.load(out)==S::Fault); }
	{ Flash f=baseline; Anchor h=saved; Auth wrong; Log reboot(f,wrong,h); CHECK(reboot.load(out)==S::Fault); }
	CHECK(log.append(&a,c,yes)==W::Conflict);
	for(unsigned i=0;i<100;++i){ flash.budget=512; CHECK(log.append(&b,c,yes)==W::Saved); flash.budget=512; CHECK(log.append(&c,b,yes)==W::Saved); }
	CHECK(anchor.current.revision==202 && log.load(out)==S::Ready && out==b);
	{ Flash old=baseline; Log reboot(old,auth,anchor); CHECK(reboot.load(out)==S::Fault); }
}
void testFidoPolicy(){
	using namespace ss44;
	using PolicyLog=ManagerOwnerAnchoredLog<16,256,Flash,Auth,Anchor>;
	Auth auth; auth.key.fill(0x73); Flash flash; Anchor anchor;
	bool virgin=false; auto manufacturing=[&](){ return virgin; }; auto yes=[](){ return true; };
	using Store=FidoPresenceAnchoredStore<256,Flash,Auth,Anchor,decltype(manufacturing)>;
	PolicyLog log(flash,auth,anchor); Store store(log,manufacturing);
	const FidoPresenceConfig initial{},next{{PresenceMode::Key,1,0}};
	FidoPresenceConfig out=next;
	CHECK(!store.load(out,ConfigApprovalKeys,yes) && out.presence.keys==1);
	CHECK(store.provisionDefault(ConfigApprovalKeys,yes)==W::Denied);
	virgin=true; CHECK(store.provisionDefault(ConfigApprovalKeys,yes)==W::Saved); virgin=false;
	CHECK(store.load(out,ConfigApprovalKeys,yes) && out.presence.keys==FidoPolicy.keys);
	CHECK(store.replace(next,initial,ConfigApprovalKeys,yes)==W::Conflict);
	CHECK(store.replace(initial,next,1,yes)==W::Failed);
	const auto oldFlash=flash; const auto oldAnchor=anchor;
	// 非現用画像の全書込み境界で旧方針を維持する。
	for(unsigned cut=0;cut<=256;++cut){
		Flash f=oldFlash; Anchor a=oldAnchor; f.budget=cut; PolicyLog writer(f,auth,a); Store s(writer,manufacturing);
		const auto r=s.replace(initial,next,ConfigApprovalKeys,yes); PolicyLog reboot(f,auth,a); Store restored(reboot,manufacturing);
		CHECK(restored.load(out,ConfigApprovalKeys,yes));
		if(cut==256){ CHECK(r==W::Saved && out.presence.keys==1); }
		else{ CHECK(r==W::Failed && out.presence.keys==FidoPolicy.keys); }
	}
	for(bool committed:{false,true}){
		Flash f=oldFlash; Anchor a=oldAnchor; a.result=OwnerAnchorWrite::Uncertain; a.uncertainSaved=committed;
		PolicyLog writer(f,auth,a); Store s(writer,manufacturing);
		CHECK(s.replace(initial,next,ConfigApprovalKeys,yes)==W::Uncertain && s.faulted() && !s.load(out,ConfigApprovalKeys,yes));
		PolicyLog reboot(f,auth,a); Store restored(reboot,manufacturing);
		CHECK(restored.load(out,ConfigApprovalKeys,yes) && out.presence.keys==(committed?1u:FidoPolicy.keys));
	}
	CHECK(store.replace(initial,next,ConfigApprovalKeys,yes)==W::Saved && store.load(out,ConfigApprovalKeys,yes) && out.presence.keys==1);
	{ Flash f=oldFlash; PolicyLog reboot(f,auth,anchor); Store restored(reboot,manufacturing); CHECK(!restored.load(out,ConfigApprovalKeys,yes) && restored.faulted()); }
	// 真正なMACでも構造不正な方針は拒否し、自動的な既定値復帰をしない。
	PolicyLog::Payload image{},bad{}; CHECK(log.load(image)==S::Ready); CHECK(log.append(&image,bad,yes)==W::Saved);
	CHECK(!store.load(out,ConfigApprovalKeys,yes) && out.presence.keys==1 && store.faulted());
	virgin=true; CHECK(store.provisionDefault(ConfigApprovalKeys,yes)==W::Uncertain);
}
void testProtectedCommit(){
	using namespace ss44;
	using PolicyLog=ManagerOwnerAnchoredLog<16,256,Flash,Auth,Anchor>;
	using T=ManagerTransport;
	for(unsigned reason=0;reason<6;++reason){
		Auth auth; auth.key.fill(0x73); Flash flash; Anchor anchor;
		bool virgin=true; auto manufacturing=[&](){ return virgin; }; auto yes=[](){ return true; };
		using Store=FidoPresenceAnchoredStore<256,Flash,Auth,Anchor,decltype(manufacturing)>;
		PolicyLog log(flash,auth,anchor); Store store(log,manufacturing);
		CHECK(store.provisionDefault(ConfigApprovalKeys,yes)==W::Saved); virgin=false;
		ManagerAccess access({true,true,false}); ManagerOwnerSession owner(access); ManagerWriteCoordinator coordinator(access,owner);
		const FidoPresenceConfig next{{PresenceMode::Key,1,0}};
		auto applyOk=[](const FidoPresenceConfig&){ return true; }; auto applyFail=[](const FidoPresenceConfig&){ return false; };
		FidoPresenceSettings settings(access,reason==3?+applyFail:+applyOk,[](const FidoPresenceConfig& p){ return p.valid(ConfigApprovalKeys); });
		ManagerFidoPresence manager(settings,coordinator); std::uint32_t now=10;
		CHECK(access.select(ManagerMode::Secure,true)); const auto login=owner.beginLogin(1,T::VerifiedHttps,now); CHECK(login && owner.complete(1,login,true,now));
		const auto id=manager.prepare(1,T::VerifiedHttps,next,now); CHECK(id); const auto reauth=manager.beginReauth(1,id,T::VerifiedHttps,now); CHECK(reauth && owner.complete(1,reauth,true,now));
		CHECK(manager.queueCommit(1,id,T::VerifiedHttps,now,true,true));
		if(reason==1){ flash.budget=128; }
		if(reason==2){ anchor.result=OwnerAnchorWrite::Uncertain; anchor.uncertainSaved=true; }
		if(reason==5){ anchor.current={}; }
		bool stopped=false;
		const bool ok=manager.advanceProtectedCommit(1,id,T::VerifiedHttps,store,[&](){ return now; },[&](std::uint32_t){ return reason!=4; },[](){ return ConfigApprovalKeys; },[&](){ stopped=true; });
		CHECK(ok==(reason==0) && stopped==(reason==2 || reason==3 || reason==5) && settings.faulted()==stopped && !coordinator.writeActive());
		FidoPresenceRecord record{}; CHECK(manager.readRecord(record)==!stopped);
		if(stopped){ CHECK(access.mode()==ManagerMode::Restricted && !settings.accepts(next)); }
		PolicyLog reboot(flash,auth,anchor); Store restored(reboot,manufacturing); FidoPresenceConfig current;
		if(reason==5){ CHECK(!restored.load(current,ConfigApprovalKeys,yes)); }
		else{ CHECK(restored.load(current,ConfigApprovalKeys,yes) && current.presence.keys==((reason==0 || reason==2 || reason==3)?1u:FidoPolicy.keys)); }
		CHECK(settings.policy().presence.keys==(reason==0?1u:FidoPolicy.keys));
	}
}
int main(){ testLog(); testFidoPolicy(); testProtectedCommit(); std::cout<<"owner anchored log PASS\n"; }

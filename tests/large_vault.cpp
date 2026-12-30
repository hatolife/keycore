#include "large_vault_fixture.hpp"

namespace {
using namespace large_fixture;
void exhaustion(Fixture& f,DeviceKeys& keys){
	Storage data; Service service(f);
	service.limit=1;
	{
		Trial empty(f,keys,data,service);
		REQUIRE(empty.vault.initialize(f.dek,empty.guard)==S::Full);
		REQUIRE(!empty.flash.writes && !empty.flash.eraseCount && !service.writes);
	}
	service.limit=3;
	{
		Trial t(f,keys,data,service);
		REQUIRE(t.vault.initialize(f.dek,t.guard)==S::Ok);
		REQUIRE(t.put(1,1,f.factor)==S::Ok && service.writes==2);
	}
	// 最終枠を残し、現用の読取りは維持する。再起動・再試行でもFlashを消耗しない。
	for(unsigned i=0;i<4;++i){
		Trial t(f,keys,data,service);
		REQUIRE(t.version()==2 && !t.anchor.hasCommitCapacity());
		REQUIRE(t.put(2,1,f.other)==S::Full);
		REQUIRE(t.vault.erase(2,1,f.dek,t.guard)==S::Full);
		REQUIRE(t.check(2,1,f.factor)==S::Ok);
		REQUIRE(!t.flash.eraseCount && !t.flash.writes && service.writes==2);
	}
	service.limit=2;
	Trial blocked(f,keys,data,service);
	REQUIRE(blocked.put(2,1,f.other)==S::Failed);
	REQUIRE(!blocked.anchor.hasCommitCapacity() && !blocked.flash.eraseCount && !blocked.flash.writes);
	std::cout<<"Vault reserved or exhausted anchor: no Flash writes PASS\n";
}
void functional(Fixture& f,DeviceKeys& keys){
	Service remote(f);
	Storage data;
	Trial t(f,keys,data,remote);
	auto& v=t.vault;
	auto& guard=t.guard;
	Word test=99;
	REQUIRE(v.version(test,f.dek,guard)==S::Missing && test==99);
	REQUIRE(v.initialize(f.dek,guard)==S::Ok && t.version()==1);
	REQUIRE(v.initialize(f.dek,guard)==S::Conflict);
	REQUIRE(v.version(test,f.other,guard)==S::Failed && test==99);
	REQUIRE(t.put(0,1,f.other)==S::Invalid && t.put(1,0,f.other)==S::Invalid);
	REQUIRE(t.put(1,193,f.other)==S::Invalid && t.put(UINT32_MAX,1,f.other)==S::Full);
	REQUIRE(t.put(2,1,f.other)==S::Conflict && t.check(1,1,f.other)==S::Missing);
	REQUIRE(v.erase(1,1,f.dek,guard)==S::Missing && v.restore(1,1,f.dek,guard)==S::Missing);
	REQUIRE(t.put(1,1,f.other,H::Retain)==S::Ok && t.version()==2);
	REQUIRE(v.restore(2,1,f.dek,guard)==S::Missing);
	REQUIRE(t.put(2,2,f.factor)==S::Ok && t.check(3,1,f.other)==S::Ok);
	REQUIRE(t.put(3,1,f.factor,H::Retain)==S::Ok && t.check(4,1,f.factor)==S::Ok);
	REQUIRE(v.restore(4,2,f.dek,guard)==S::Missing);
	REQUIRE(v.purge(4,1,f.dek,guard)==S::Ok && !data.erased(4) && !data.erased(5) && data.erased(6));
	REQUIRE(t.put(4,5,f.factor)==S::Ok && v.restore(4,1,f.dek,guard)==S::Conflict);
	REQUIRE(v.restore(5,1,f.dek,guard)==S::Ok && t.check(6,1,f.other)==S::Ok && t.check(6,2,f.factor)==S::Ok);
	REQUIRE(v.restore(6,1,f.dek,guard)==S::Missing);
	REQUIRE(t.put(6,1,f.factor,H::Retain)==S::Ok);
	REQUIRE(v.erase(7,1,f.dek,guard)==S::Ok && v.restore(8,1,f.dek,guard)==S::Missing);
	REQUIRE(v.purge(7,1,f.dek,guard)==S::Conflict && v.purge(8,1,f.dek,guard)==S::Ok);
	REQUIRE(data.erased(4) && !data.erased(5) && data.erased(6));
	REQUIRE(t.check(8,1,f.other)==S::Missing && t.check(8,2,f.factor)==S::Ok && t.check(8,5,f.factor)==S::Ok);
	REQUIRE(t.put(8,1,f.factor)==S::Ok);
	for(const auto* k:{&f.dek,&f.other,&f.factor}){
		REQUIRE(std::search(data.data.begin(),data.data.end(),k->data(),k->data()+k->size())==data.data.end());
	}
	constexpr auto size=Trial::Vault::capacity();
	REQUIRE(size==192 && Trial::Vault::sectors()==148);
	for(unsigned i=1;i<=size;++i){ REQUIRE(t.put(8+i,i,i%2?f.factor:f.other)==S::Ok); }
	Trial rebooted(f,keys,data,remote);
	REQUIRE(rebooted.version()==201);
	for(unsigned i=1;i<=size;++i){ REQUIRE(rebooted.check(201,i,i%2?f.factor:f.other)==S::Ok); }
	REQUIRE(rebooted.put(201,size+1,f.factor)==S::Invalid && rebooted.version()==201);
	std::cout<<"Full vault "<<size<<" items in "<<Trial::Vault::sectors()*Sector<<" bytes, host object "<<sizeof(v)<<" bytes PASS\n";
}
void power(Fixture& f,DeviceKeys& keys){
	Service good(f);
	Storage baseline;
	Trial t(f,keys,baseline,good);
	REQUIRE(t.vault.initialize(f.dek,t.guard)==S::Ok && t.put(1,1,f.other)==S::Ok && t.put(2,1,f.factor,H::Retain)==S::Ok);
	Service remote=good;
	Storage data=baseline;
	Trial probe(f,keys,data,remote);
	REQUIRE(probe.put(3,1,f.other,H::Retain)==S::Ok);
	const auto& geometry=probe.flash;
	REQUIRE(geometry.eraseCount==3 && geometry.writes==33 && probe.rng.calls==9);
	const auto reset=[&](){
		std::copy_n(baseline.data.data(),7*Sector,data.data.data());
		remote=good;
	};
	unsigned count=0;
	const auto run=[&](const auto& setup){
		reset();
		{
			Trial partial(f,keys,data,remote);
			setup(partial);
			const auto result=partial.put(3,1,f.other,H::Retain);
			REQUIRE(result==S::Failed || result==S::Denied);
			REQUIRE(remote.head==good.head && remote.writes==good.writes);
		}
		Trial resumed(f,keys,data,remote);
		REQUIRE(resumed.check(3,1,f.factor)==S::Ok);
		REQUIRE(resumed.vault.restore(3,1,f.dek,resumed.guard)==S::Ok && resumed.check(4,1,f.other)==S::Ok);
		++count;
	};
	for(unsigned i=1;i<=geometry.writes;++i){
		for(unsigned n=0;n<=PageBytes;++n){ run([&](Trial& x){ x.flash.cutPage=i; x.flash.cutBytes=n; }); }
	}
	for(unsigned i=1;i<=geometry.eraseCount;++i){
		for(unsigned n=0;n<=Sector;++n){ run([&](Trial& x){ x.flash.cutErase=i; x.flash.cutBytes=n; }); }
	}
	for(unsigned i=1;i<=geometry.reads;++i){
		run([&](Trial& x){ x.flash.cutRead=i; });
		run([&](Trial& x){ x.flash.corrupt=i; });
	}
	for(unsigned i=1;i<=probe.guard.calls;++i){ run([&](Trial& x){ x.guard.expire=i; }); }
	for(unsigned i=2;i<=probe.rng.calls;++i){ run([&](Trial& x){ x.rng.fail=i; }); }
	std::cout<<"Interruptions incl. "<<geometry.writes*(PageBytes+1)<<" program, "<<geometry.eraseCount*(Sector+1)
		<<" erase, "<<geometry.reads*2<<" read, "<<probe.guard.calls<<" expiry, "<<count<<" total PASS\n";
	for(auto mode:{Service::Lost,Service::NotSent,Service::Denied,Service::Fail,Service::Replaced}){
		reset();
		Trial lost(f,keys,data,remote);
		remote.response=mode;
		const auto rc=lost.put(3,1,f.other,H::Retain);
		if(mode==Service::Lost || mode==Service::NotSent){
			REQUIRE(rc==S::Uncertain && lost.put(3,1,f.other)==S::Denied && lost.check(3,1,f.factor)==S::Denied);
			const auto resolution=lost.anchor.reconcile();
			REQUIRE(resolution==(mode==Service::Lost?AnchorResolution::Committed:AnchorResolution::Previous));
			REQUIRE(lost.check(4,1,f.other)==S::Denied);
		}else{ REQUIRE(rc==(mode==Service::Denied?S::Denied:mode==Service::Replaced?S::Conflict:S::Failed)); }
		remote.response=Service::Good;
		Trial resumed(f,keys,data,remote);
		if(mode==Service::Lost){
			REQUIRE(resumed.check(4,1,f.other)==S::Ok && resumed.put(3,1,f.other)==S::Conflict);
		}else{ REQUIRE(resumed.check(3,1,f.factor)==S::Ok); }
	}
	// 破棄した候補のAEADが有効でも、同世代の現用区画・索引と差し替えて使えない。
	reset();
	Trial abandoned(f,keys,data,remote);
	remote.response=Service::Denied;
	REQUIRE(abandoned.put(3,1,f.factor)==S::Denied);
	Storage previous=data;
	remote.response=Service::Good;
	Trial retry(f,keys,data,remote);
	REQUIRE(retry.put(3,1,f.other)==S::Ok && retry.check(4,1,f.other)==S::Ok);
	const Storage final=data;
	for(unsigned s:{1u,2u,6u}){
		data=final;
		std::copy_n(previous.at(s),Sector,data.at(s));
		Trial reboot(f,keys,data,remote);
		REQUIRE(reboot.check(4,1,f.other)==S::Failed);
	}
	data=baseline;
	Trial rollback(f,keys,data,remote);
	REQUIRE(rollback.check(3,1,f.factor)==S::Failed);
	data=final;
	for(unsigned i=0;i<Sector;++i){
		for(unsigned s:{2u,6u}){
			data.at(s)[i]^=1;
			Trial fault(f,keys,data,remote);
			REQUIRE(fault.check(4,1,f.other)==S::Failed);
			data.at(s)[i]^=1;
		}
	}
	std::cout<<"CAS loss/reconcile, same-generation substitution, rollback and 8192 byte mutations PASS\n";
}
void output(Fixture& f,DeviceKeys& keys){
	Service service(f);
	Storage data;
	Trial t(f,keys,data,service);
	auto& v=t.vault;
	REQUIRE(v.initialize(f.dek,t.guard)==S::Ok);
	vd::Format::Records fields{{{1,f.vault.data(),16},{2},{3,f.factor.data(),32},{4}}};
	for(unsigned i=0;i<4;++i){
		auto invalid=fields;
		invalid[i].size=1024;
		REQUIRE(v.put(1,1,invalid,H::Discard,f.dek,t.guard)==S::Invalid);
		invalid=fields; invalid[i].id=11;
		REQUIRE(v.put(1,1,invalid,H::Discard,f.dek,t.guard)==S::Invalid);
	}
	// KCVS形式から個別移行する。試験では暗号化した旧画像の認証完了後にだけ参照する。
	using Old=VaultSnapshot<512,4>;
	const Old old(std::array<VaultSnapshotSpec,4>{{{1,80},{2,96},{3,128},{4,128}}});
	SecretBuffer<512> input,verified;
	VaultDataImage<512> encrypted;
	VaultMbedTlsAead aead;
	REQUIRE(old.encode(input,fields) && sealVaultData(encrypted,f.target(),f.other,input,aead,t.rng));
	input.clear();
	REQUIRE(openVaultData(verified,f.target(),f.other,encrypted.bytes.data(),encrypted.bytes.size(),aead));
	Old::Records migrated;
	REQUIRE(old.decode(migrated,verified) && v.put(1,1,migrated,H::Discard,f.dek,t.guard)==S::Ok);
	verified.clear();
	const Byte* seen=nullptr;
	unsigned calls=0;
	auto consume=[&](const Byte* p,std::size_t n){
		seen=p; ++calls;
		REQUIRE(n==32 && !mbedtls_ct_memcmp(p,f.factor.data(),32));
		REQUIRE(t.check(2,1,f.factor)==S::Denied && t.put(2,1,f.factor)==S::Denied);
		return true;
	};
	Permit active{f.vault,2,1};
	REQUIRE(v.use(2,1,f.dek,active,consume)==S::Ok && calls==1 && vd::zero(seen,32));
	REQUIRE(v.use(2,1,f.dek,active,consume)==S::Denied);
	for(unsigned i=1;i<=active.calls;++i){
		Permit expire{f.vault,2,1}; expire.expire=i;
		REQUIRE(v.use(2,1,f.dek,expire,consume)==S::Denied);
	}
	for(unsigned i=0;i<6;++i){
		Permit deny{f.vault,2,1};
		switch(i){
		case 0: deny.target=2; break;
		case 1: deny.version=1; break;
		case 2: deny.vault[8]^=1; break;
		case 3: deny.granted=false; break;
		case 4: deny.disconnect=true; break;
		case 5: deny.refuse=true; break;
		}
		REQUIRE(v.use(2,1,f.dek,deny,consume)==S::Denied);
	}
	REQUIRE(calls==1 && vd::zero(seen,32));
	Permit closed{f.vault,2,1};
	REQUIRE(v.use(2,1,f.dek,closed,[&](const Byte* p,std::size_t n){ consume(p,n); return false; })==S::Failed);
	REQUIRE(calls==2 && closed.used && vd::zero(seen,32));
	Permit error{f.vault,2,1};
	try {
		v.use(2,1,f.dek,error,[&](const Byte* p,std::size_t n)->bool{ consume(p,n); throw 42; });
		REQUIRE(false);
	}catch(int code){ REQUIRE(code==42 && vd::zero(seen,32) && t.version()==2); }
	for(unsigned n=0;n<2;++n){
		Trial torn(f,keys,data,service);
		torn.flash.cutErase=n+1; torn.flash.cutBytes=511;
		REQUIRE(torn.vault.purge(2,1,f.dek,torn.guard)==S::Failed);
		REQUIRE(t.check(2,1,f.factor)==S::Ok);
	}
	REQUIRE(v.purge(2,1,f.dek,t.guard)==S::Ok);
	std::cout<<"KCVS migration, single use, reentry, disconnection, erasure, purge restart PASS\n";
}
}
int main(){
	large_fixture::Fixture f;
	large_fixture::DeviceKeys keys;
	REQUIRE(keys.start(large_fixture::boot(f.enrollment.device),f.enrollment,f.page));
	exhaustion(f,keys);
	functional(f,keys);
	output(f,keys);
	power(f,keys);
}

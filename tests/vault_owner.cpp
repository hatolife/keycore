#include "large_vault_fixture.hpp"
#include "../keycore/platform/rp2350/vault_owner_log.hpp"

namespace {
using namespace large_fixture;
using Image=vault_owner::Image;
using Record=vault_owner::Record;
constexpr Byte Limit=3;
bool same(const Key& a,const Key& b){ return !mbedtls_ct_memcmp(a.data(),b.data(),a.size()); }
struct Remote:Service {
	unsigned stop=0,calls=0;
	Response fault=Good;
	using Service::Service;
	template<class Guard> bool replace(const AnchorRequest& r,Guard grant,AnchorReceipt& receipt){
		response=++calls==stop?fault:Good;
		return Service::replace(r,grant,receipt);
	}
};
using Owner=VaultOwnerLog<Flash,Remote>;
struct Gate {
	unsigned calls=0,expire=0;
	bool enabled=true;
	bool operator()(){ return ++calls!=expire && enabled; }
};
struct Confirm {
	Key secret;
	Word generation=0;
	unsigned calls=0;
	bool accept=true;
	std::function<void()> during;
	bool operator()(const VaultBinding& b,const Key& token){
		REQUIRE(vault_wrap_detail::nonzero(token));
		++calls; generation=b.generation;
		std::copy_n(token.data(),token.size(),secret.data());
		if(during){ during(); }
		return accept;
	}
};
struct Store {
	Fixture& f;
	DeviceKeys& keys;
	Storage data;
	Remote server;
	Rng rng;
	Store(Fixture& fixture,DeviceKeys& k):f(fixture),keys(k),server(f){
		server.scope.purpose=AnchorPurpose::Owner;
		data.data.resize(2*Sector);
	}
	bool absent(const Key& secret){
		const auto& d=data.data;
		return std::search(d.begin(),d.end(),secret.data(),secret.data()+secret.size())==d.end();
	}
};
struct Connection {
	Store& store;
	Flash flash;
	Owner log;
	Gate guard,virgin;
	explicit Connection(Store& s,Byte limit=Limit)
		:store(s),flash{s.data},log(flash,s.server,s.keys,s.server.scope,session(s.rng),s.f.vault,limit){}
	bool enroll(Confirm& confirm){
		return log.enroll(store.f.factor.data(),32,ManagerKdfMin,store.rng,guard,virgin,confirm);
	}
	bool rescue(Word gen,const Key& token,Confirm& confirm){
		return log.recover(gen,token,store.f.other.data(),32,ManagerKdfMin,store.rng,guard,confirm);
	}
	bool change(Word gen,const Key& old,const Key& next,Confirm& confirm){
		return log.change(gen,old.data(),32,next.data(),32,ManagerKdfMin,store.rng,guard,confirm);
	}
	void expect(Word gen,Byte attempts=Limit,Byte recovery=Limit){
		Owner::Status value;
		REQUIRE(log.status(value,guard) && value.generation==gen && value.attempts==attempts && value.recovery==recovery);
	}
	void reject(Word gen,const Key& password){
		REQUIRE(!log.use(gen,password.data(),32,std::ref(guard),[](const Key&){ REQUIRE(false); return true; }));
	}
};
void setup(Store& s,Confirm& confirm){
	Connection c(s);
	REQUIRE(c.enroll(confirm) && confirm.calls==1 && confirm.generation==1 && s.server.head.revision==1);
	REQUIRE(s.absent(confirm.secret) && s.absent(s.f.factor));
	c.expect(1);
}
void normal(Fixture& f,DeviceKeys& keys){
	Store s(f,keys);
	Confirm initial,changed,rescued;
	Connection first(s);
	Owner::Status status;
	first.virgin.enabled=false;
	REQUIRE(!first.enroll(initial) && !initial.calls && !first.flash.writes);
	first.virgin.enabled=true;
	initial.accept=false;
	REQUIRE(!first.enroll(initial) && initial.calls==1 && !first.flash.writes);
	initial.accept=true;
	initial.during=[&](){ REQUIRE(!first.log.status(status,first.guard) && !first.enroll(initial)); };
	REQUIRE(first.enroll(initial) && initial.calls==2 && s.server.head.revision==1);
	REQUIRE(!first.enroll(initial) && initial.calls==2);
	REQUIRE(!first.log.use(1,nullptr,0,first.guard,[](const Key&){ return true; }));
	Connection(s).reject(2,f.factor);
	REQUIRE(s.server.head.revision==1);
	Connection(s).reject(1,f.other);
	Connection(s).expect(1,2);
	// 別接続が試行を消費した後に旧接続を使い続けない。
	first.reject(1,f.factor);
	Connection active(s);
	// 同じDEKで既存のデータを保持する。秘密鍵はコールバックの外へ返さない。
	Service service(f);
	Storage data;
	Trial t(f,keys,data,service);
	auto allow=[](){ return true; };
	auto start=[&](const Key& dek){
		REQUIRE(!active.log.status(status,active.guard) && s.absent(dek));
		const vd::Format::Records r{{{1,f.vault.data(),16},{2},{3,f.other.data(),32},{4}}};
		return t.vault.initialize(dek,allow)==S::Ok && t.vault.put(1,187,r,H::Discard,dek,allow)==S::Ok;
	};
	auto verify=[&](const Key& dek){
		Permit p{f.vault,2,187};
		return t.vault.use(2,187,dek,p,[&](const Byte* clear,std::size_t n){
			return n==32 && !mbedtls_ct_memcmp(f.other.data(),clear,n);
		})==S::Ok;
	};
	REQUIRE(active.log.use(1,f.factor.data(),32,allow,start));
	active.expect(1);
	REQUIRE(active.change(1,f.factor,f.dek,changed) && changed.generation==2 && !same(initial.secret,changed.secret));
	REQUIRE(s.absent(changed.secret));
	Connection(s).expect(2);
	Connection(s).reject(1,f.factor);
	Connection(s).reject(2,f.factor);
	REQUIRE(Connection(s).log.use(2,f.dek.data(),32,allow,verify));
	REQUIRE(!Connection(s).rescue(2,initial.secret,rescued) && !rescued.calls);
	Connection(s).expect(2,3,2);
	for(unsigned i=0;i<Limit;++i){ Connection(s).reject(2,f.factor); }
	const auto rev=s.server.head.revision;
	Connection(s).reject(2,f.dek);
	REQUIRE(rev==s.server.head.revision);
	Connection(s).expect(2,0,2);
	REQUIRE(Connection(s).rescue(2,changed.secret,rescued) && rescued.generation==3 && !same(changed.secret,rescued.secret));
	Connection(s).expect(3);
	REQUIRE(Connection(s).log.use(3,f.other.data(),32,allow,verify));
	for(unsigned i=0;i<Limit;++i){ REQUIRE(!Connection(s).rescue(3,changed.secret,initial)); }
	Connection(s).expect(3,3,0);
	REQUIRE(!Connection(s).rescue(3,rescued.secret,initial) && s.absent(rescued.secret));
	std::cout<<"Owner enrollment, refusal, reentry, change, recovery, both limits and retained vault PASS\n";
}
// 復旧キー照合の前に必ず予約する。無効な試験キーで全ての電断位置を検査し、PBKDF2には進ませない。
void cuts(const Store& base){
	auto attempt=[](Store& s,Connection& c,bool interrupted=true){
		Confirm unused;
		REQUIRE(!c.rescue(1,s.f.dek,unused) && unused.calls==0 && c.flash.interrupted==interrupted);
	};
	Store ok=base;
	Connection good(ok);
	attempt(ok,good,false);
	REQUIRE(good.flash.eraseCount==1 && good.flash.writes==2 && ok.server.head.revision==2);
	Connection(ok).expect(1,3,2);
	unsigned cuts=0;
	for(unsigned sector=0;sector<3;++sector){
		for(unsigned i=0;i<=(sector?PageBytes:Sector);++i){
			Store s=base;
			Connection c(s);
			c.flash.cutBytes=i;
			if(sector){ c.flash.cutPage=sector; }
			else{ c.flash.cutErase=1; }
			attempt(s,c);
			REQUIRE(s.server.head.revision==1);
			Connection(s).expect(1);
			++cuts;
		}
	}
	for(unsigned i=1;i<=good.flash.reads;++i){
		for(unsigned fail:{0,1}){
			Store s=base;
			Connection c(s);
			if(fail){ c.flash.cutRead=i; }
			else{ c.flash.corrupt=i; }
			attempt(s,c,fail);
			Connection(s).expect(1,3,s.server.head.revision==1?3:2);
		}
	}
	for(unsigned i=1;i<=good.guard.calls;++i){
		Store s=base;
		Connection c(s);
		c.guard.expire=i;
		attempt(s,c,false);
		Connection(s).expect(1,3,s.server.head.revision==1?3:2);
	}
	for(unsigned i=0;i<512;++i){
		Store s=base;
		s.data.data[i]^=1;
		Connection c(s);
		Owner::Status v{9,9,9};
		REQUIRE(!c.log.status(v,c.guard) && !v.generation && !v.attempts && !v.recovery);
		c.reject(1,s.f.factor);
		REQUIRE(!c.flash.writes && s.server.head.revision==1);
	}
	ok.data=base.data;
	Connection stale(ok);
	Owner::Status status;
	REQUIRE(!stale.log.status(status,stale.guard));
	stale.reject(1,ok.f.factor);
	REQUIRE(!stale.flash.writes);
	std::cout<<"Recovery reservation: "<<cuts<<" byte cuts, "<<good.flash.reads*2<<" read errors, "<<good.guard.calls
		<<" expirations, 512 changes and old storage PASS\n";
}
void uncertain(const Store& base,const Key& token){
	unsigned cases=0;
	for(unsigned op=0;op<4;++op){
		for(unsigned at=1;at<=(op==0?1:op==1?2:op==2?3:2);++at){
			for(auto failure:{Service::NotSent,Service::Lost}){
				Store s=base;
				if(op==0){ s.server.head={}; s.server.calls=0; }
				const unsigned before=s.server.head.revision;
				s.server.stop=s.server.calls+at;
				s.server.fault=failure;
				Connection c(s);
				Confirm confirm;
				switch(op){
				case 0: REQUIRE(!c.enroll(confirm)); break;
				case 1: c.reject(1,s.f.factor); break;
				case 2: REQUIRE(!c.change(1,s.f.factor,s.f.other,confirm)); break;
				case 3: REQUIRE(!c.rescue(1,token,confirm)); break;
				}
				REQUIRE(c.log.uncertain() && s.server.calls==s.server.stop);
				unsigned done=at-(failure==Service::NotSent?1:0);
				REQUIRE(s.server.head.revision==before+done);
				auto writes=c.flash.writes;
				c.reject(1,s.f.factor);
				REQUIRE(!c.enroll(confirm) && c.flash.writes==writes && s.server.calls==s.server.stop);
				Connection fresh(s);
				if(!op && !done){
					Owner::Status status;
					REQUIRE(!fresh.log.status(status,fresh.guard));
				}else if((op==2 && done==3) || (op==3 && done==2)){ fresh.expect(2); }
				else if(op==3 && done==1){ fresh.expect(1,3,2); }
				else{ fresh.expect(1,(op==1 || op==2) && done==1?2:3); }
				++cases;
			}
		}
	}
	std::cout<<"Enrollment, reservation, approval, renewal and recovery: "<<cases<<" lost CAS responses PASS\n";
}
void validation(const Store& base,const Key& token){
	auto& f=base.f;
	const auto b=VaultBinding{f.vault,1,VaultUnlock::Owner};
	Image first,round;
	std::copy_n(base.data.data.begin()+8,first.size(),first.begin());
	Record out;
	REQUIRE(out.decode(first,b,Limit) && out.encode(round,b,Limit) && round==first);
	unsigned errors=0;
	auto reject=[&](unsigned index,unsigned count,Byte fill){
		auto changed=first;
		std::fill_n(changed.begin()+index,count,fill);
		REQUIRE(!out.decode(changed,b,Limit) && out.encode(round,b,Limit) && round==first);
		++errors;
	};
	for(unsigned index:{0,1,2,3,4,5,8,12,16,20,40,44,61,65,69,73,133,137,138,155,159,219,223,224,241,245}){
		reject(index,index==12 || index==16 || index==20?4:index==73 || index==159 || index==245?12:1,0);
	}
	reject(6,1,4); reject(7,1,4); reject(24,16,0); reject(20,4,255);
	for(unsigned kind=0;kind<7;++kind){
		Store s=base;
		auto vault=f.vault,sessionId=session(s.rng);
		Byte limit=Limit;
		switch(kind){
		case 0: vault[3]^=1; break;
		case 1: s.server.scope.purpose=AnchorPurpose::Vault; break;
		case 2: ++s.server.scope.generation; break;
		case 3: s.server.scope.device[1]^=1; break;
		case 4: s.server.scope.key[1]^=1; break;
		case 5: sessionId={}; break;
		case 6: limit=4; break;
		}
		Flash flash{s.data};
		Owner log(flash,s.server,s.keys,s.server.scope,sessionId,vault,limit);
		Owner::Status status;
		Confirm confirm;
		Gate guard;
		REQUIRE(!log.status(status,guard) && !log.recover(1,token,f.other.data(),32,ManagerKdfMin,s.rng,guard,confirm));
		REQUIRE(!confirm.calls && !flash.writes && !flash.eraseCount);
	}
	for(unsigned remaining:{0,1,2,3}){
		Store s=base;
		s.server.limit=1+remaining;
		Connection c(s);
		Confirm rejected;
		REQUIRE(!c.change(1,f.factor,f.other,rejected));
		if(remaining<3){ c.reject(1,f.factor); REQUIRE(!c.rescue(1,token,rejected)); }
		REQUIRE(!c.flash.eraseCount && !c.flash.writes && !rejected.calls);
	}
	Store revoked=base;
	Connection c(revoked);
	Confirm pending;
	pending.during=[&](){ c.guard.enabled=false; };
	REQUIRE(!c.rescue(1,token,pending) && pending.calls==1 && revoked.server.head.revision==2);
	Connection(revoked).expect(1,3,2);
	for(unsigned failure=1;failure<=6;++failure){
		Store s(f,base.keys);
		Connection enroll(s);
		Confirm confirm;
		s.rng.fail=s.rng.calls+failure;
		REQUIRE(!enroll.enroll(confirm) && !confirm.calls && !enroll.flash.eraseCount && !s.server.head.revision);
	}
	std::cout<<"Owner validation: "<<errors<<" invalid layouts, 7 identity faults, 4 capacity limits, late denial and 6 RNG faults PASS\n";
}
}
int main(){
	Fixture f;
	DeviceKeys keys;
	REQUIRE(keys.start(boot(f.enrollment.device),f.enrollment,f.page));
	normal(f,keys);
	Store sample(f,keys); Confirm token; setup(sample,token);
	validation(sample,token.secret);
	cuts(sample);
	uncertain(sample,token.secret);
}

#include "se050_applet.hpp"
#include "se050_t1_peer.hpp"
#include "../keycore/platform/rp2350/se050_t1_element.hpp"

#include <mbedtls/aes.h>
#include <mbedtls/cmac.h>
namespace {
unsigned cryptoCalls=0,failAt=0;
}
extern "C" {
int __real_mbedtls_cipher_cmac(const mbedtls_cipher_info_t*,const Byte*,std::size_t,const Byte*,std::size_t,Byte*);
int __wrap_mbedtls_cipher_cmac(const mbedtls_cipher_info_t* cipher,const Byte* key,std::size_t bits,
	const Byte* in,std::size_t n,Byte* out){
	if(++cryptoCalls==failAt){ return -1; }
	return __real_mbedtls_cipher_cmac(cipher,key,bits,in,n,out);
}
int __real_mbedtls_aes_crypt_cbc(mbedtls_aes_context*,int,std::size_t,Byte*,const Byte*,Byte*);
int __wrap_mbedtls_aes_crypt_cbc(mbedtls_aes_context* ctx,int mode,std::size_t n,Byte* iv,const Byte* in,Byte* out){
	if(++cryptoCalls==failAt){ return -1; }
	return __real_mbedtls_aes_crypt_cbc(ctx,mode,n,iv,in,out);
}
}

namespace {
bool exercise(Se050P256<Se050AesSession>& driver,Authority& authority){
	Se050Capacity capacity;
	if(!driver.probe(capacity)){ CHECK(!capacity.bytes); return false; }
	CHECK(capacity.saturated && capacity.bytes==0x7fff);
	FidoElement<Se050P256<Se050AesSession>,Authority> service(driver,authority,{PresenceMode::Key,1,0},1);
	ElementOutput out;
	auto approve=[&](){
		for(unsigned k:{0,0,1,1,0,0}){
			authority.sample.now+=20; authority.sample.keys=k;
			auto result=service.poll(out);
			if(result!=R::Waiting){
				if(result==R::Denied || result==R::Fault){ CHECK(clear(out)); }
				return result;
			}
			CHECK(clear(out));
		}
		return R::Waiting;
	};
	CHECK(service.beginGenerate(credential(),1000));
	if(approve()!=R::Created){ return false; }
	authority.registered=out.created;
	authority.expected=ElementOperation::Assert;
	CHECK(service.beginAssertion(authority.registered,data(),client(),1000));
	if(approve()!=R::Signed){ return false; }
	ElementEs256Verifier verify;
	CHECK(verify.load(authority.registered.point) && verify.verify(digest(),out.signature));
	authority.expected=ElementOperation::Delete;
	CHECK(service.beginDelete(authority.registered,1000));
	if(approve()!=R::Deleted){ return false; }
	CHECK(clear(out));
	return true;
}
template<class Endpoint> bool run(Endpoint& port,Source& source,Authority& authority){
	const auto p=profile();
	Se050AesSession session(port,source,p);
	CHECK(!session.authenticated(p.identity,p.session));
	if(!session.open()){ return false; }
	CHECK(!session.open() && session.authenticated(p.identity,p.session));
	auto wrong=p; wrong.session[0]^=1; wrong.identity.epoch++;
	CHECK(!session.authenticated(wrong.identity,p.session) && !session.authenticated(p.identity,wrong.session));
	Se050P256<Se050AesSession> driver(session,p);
	if(!exercise(driver,authority)){ return false; }
	session.close();
	CHECK(!session.authenticated(p.identity,p.session));
	return true;
}
}
namespace {
void failures(){
	for(unsigned at=1;at<=17;++at){
		for(unsigned fault=0;fault<8;++fault){
			Source source; Applet app(source); Authority a;
			Bytes previous;
			app.filter=[&](unsigned n,Bytes& response){
				if(n!=at){ previous=response; return true; }
				switch(fault){
				case 0:return false;
				case 1:response.back()^=1; break;
				case 2:response.pop_back(); break;
				case 3:response.resize(128); break;
				case 4:source.live=false; break;
				case 5:app.online=false; break;
				case 6:response=previous; break;
				case 7:response[n==2?21:0]^=1; break;
				}
				return true;
			};
			CHECK(!run(app,source,a));
			CHECK(app.transfers==at && app.closes==1);
			CHECK(app.wire.generateCount<=1 && app.wire.signCount<=1 && app.wire.deleteCount<=1);
		}
	}
	std::cout<<"17 boundaries: response loss, status, length, expiry, disconnect, replay, data PASS\n";
}

void profiles(){
	for(unsigned fault=0;fault<14;++fault){
		Source source; Applet app(source); auto p=profile();
		unsigned sent=0;
		switch(fault){
		case 0:p.identity.board[0]^=1; break;
		case 1:p.identity.epoch++; break;
		case 2:p.identity.principal++; break;
		case 3:p.identity.chip[1]^=1; break;
		case 4:p.session.fill(0); break;
		case 5:p.version[0]=7; break;
		case 6:app.wrongChip=true; sent=4; break;
		case 7:source.secret[0]^=1; sent=2; break;
		case 8:source.nonce.assign(8,0); break;
		case 9:source.secret.assign(16,0); break;
		case 10:source.available=false; break;
		case 11:app.sid.assign(8,0); sent=1; break;
		case 12:app.card.assign(8,0); sent=2; break;
		case 13:app.filter=[](unsigned n,Bytes& r){ if(n==2){ r[12]=0; } return true; }; sent=2; break;
		}
		Se050AesSession s(app,source,p);
		CHECK(!s.open() && !s.open() && app.closes==1 && !s.authenticated(p.identity,p.session));
		CHECK(app.transfers==sent && !app.wire.calls);
	}
	const auto p=profile();
	for(unsigned at=0;at<=6;++at){
		Source source; Applet app(source);
		Se050AesSession s(app,source,p);
		app.filter=[&](unsigned n,Bytes&){
			CHECK(!s.open() && !s.authenticated(p.identity,p.session));
			if(n==at){ s.close(); }
			return true;
		};
		if(at && at<=4){ CHECK(!s.open()); }
		else{
			CHECK(s.open());
			if(!at){
				source.live=false;
				CHECK(!s.authenticated(p.identity,p.session));
				source.live=true;
				CHECK(!s.authenticated(p.identity,p.session));
			}else{
				Se050P256<Se050AesSession> driver(s,p); Se050Capacity cap;
				CHECK(!driver.probe(cap) && !cap.bytes);
			}
		}
		CHECK(app.closes==1 && app.transfers==(at?at:4));
	}
	std::cout<<"14 identity and handshake limits, 7 reentry or expiry cases PASS\n";
}
}
namespace {
struct Chain {
	Source source;
	Applet app{source};
	Peer port;
	Authority authority;
	Se050T1Element<Peer> access{port};
	Chain(){
		port.selected=profile().version;
		port.session=[this](const Bytes& request){
			++app.transfers;
			return app.evaluate(request);
		};
	}
	bool run(std::uint32_t delay=0){
		const bool ok=access.evaluate(profile(),source,[this,delay](auto& d){
			port.now+=delay; return exercise(d,authority);
		});
		CHECK(port.halted && !port.ena && port.pulses==2 && port.frames<=20);
		return ok;
	}
};
void integrated(){
	Chain full;
	CHECK(full.run());
	CHECK(full.port.frames==20 && full.port.transactions==80 && full.port.pending.empty() && full.source.calls==1);
	CHECK(full.port.clocks==1668);
	for(unsigned offset=1;offset<=full.port.clocks;++offset){
		Chain stopped;
		stopped.port.failAt=offset;
		CHECK(!stopped.run() && stopped.port.clocks==offset);
		CHECK(stopped.app.wire.generateCount<=1 && stopped.app.wire.signCount<=1 && stopped.app.wire.deleteCount<=1);
	}
	unsigned faults=0;
	for(unsigned frame=3;frame<20;++frame){
		for(auto error:{Peer::Crc,Peer::Node,Peer::Sequence,Peer::Length,Peer::Retry,Peer::Wtx,Peer::Chain,Peer::Timeout,Peer::Status}){
			Chain bad;
			bad.port.target=frame;
			bad.port.error=error;
			CHECK(!bad.run() && bad.port.frames==frame+1);
			++faults;
		}
	}
	Chain nested,waiting,expired,wrong;
	keycore::Se050T1Probe<Peer> other(nested.port);
	unsigned attempts=0;
	waiting.port.enter=[&](){
		++attempts;
		CHECK(!other.check(profile().version));
		CHECK(!nested.access.evaluate(profile(),nested.source,[](auto&){ CHECK(false); return true; }));
	};
	CHECK(waiting.run(2000000) && attempts==waiting.port.clocks+2 && !nested.port.pulses);
	CHECK(!expired.run(30000000) && expired.port.frames==7 && !expired.app.wire.calls);
	wrong.port.selected[1]^=1;
	CHECK(!wrong.run() && !wrong.source.calls && !wrong.app.transfers);
	Chain lost;
	CHECK(!lost.access.evaluate(profile(),lost.source,[&](auto& d){
		lost.port.ena=false;
		Se050Capacity capacity;
		CHECK(!d.probe(capacity) && !capacity.bytes);
		return true;
	}) && lost.port.frames==7 && lost.port.halted);
	Chain thrown,next;
	try{
		thrown.access.evaluate(profile(),thrown.source,[](auto&)->bool{ throw 17; });
		CHECK(false);
	}catch(int n){ CHECK(n==17); }
	CHECK(thrown.port.halted && !thrown.port.ena && thrown.port.pulses==2 && next.run());
	std::cout<<"FG16 NXP T=1 + AESKey: 20 frames, "<<full.port.clocks<<" I2C byte cuts, "
		<<faults<<" frame errors, "<<attempts<<" nested attempts, timeout and version PASS\n";
}
}
int main(){
	Source source; Applet app(source); Authority a;
	CHECK(run(app,source,a));
	CHECK(app.transfers==17 && app.closes==1 && app.wire.calls==13);
	std::cout<<"NXP AESKey session and OpenSSL: generate, assert, delete PASS\n";
	const auto count=cryptoCalls;
	CHECK(count>50);
	for(unsigned n=1;n<=count;++n){
		Source keys; Applet device(keys); Authority auth;
		failAt=n; cryptoCalls=0;
		CHECK(!run(device,keys,auth) && device.closes==1);
	}
	failAt=0;
	std::cout<<count<<" CMAC/CBC failures PASS\n";
	failures(); profiles(); integrated();
}

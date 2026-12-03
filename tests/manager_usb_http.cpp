#include <keycore/manager_usb_http.hpp>
#include <keycore/manager_http_ui.hpp>
#include <cstdlib>
#include <iostream>
#include <string>
using namespace keycore;
#define CHECK(x) do { if(!(x)){ std::cerr<<__LINE__<<": "<<#x<<'\n'; std::exit(1); } }while(false)
using T=ManagerTransport; using M=ManagerMode; using R=ManagerHttpResult; using S=ManagerUsbSendResult;
struct Fixture {
	ManagerAccess access{{true,true,false}};
	int netif=0,other=0; unsigned closed=0,calls=0;
	std::uint32_t now=1;
	ManagerHttpChannel<> channel{access,"keycore.local","http://keycore.local","https://keycore.local",1024,[](void* ctx,std::uint64_t){ ++static_cast<Fixture*>(ctx)->closed; },this};
	ManagerHttpExchange<> exchange{channel};
	ManagerUsbHttp<5120,5120,17> port{access,exchange,&netif};
	std::string token,output; std::uint64_t logical=0; std::uint8_t counter=0;
	bool allow=true,stall=false,fail=false;
	const char* pointer=nullptr; std::size_t offered=0;
	static std::string get(){ return "GET / HTTP/1.1\r\nHost: keycore.local\r\n\r\n"; }
	std::string post(T t=T::Http){ const char* origin="http://keycore.local"; if(t==T::VerifiedHttps){ origin="https://keycore.local"; } return std::string("POST /api/v1/test HTTP/1.1\r\nHost: keycore.local\r\nOrigin: ")+origin+"\r\nContent-Length: 0\r\nContent-Type: application/octet-stream\r\nX-KeyCore-CSRF: "+token+"\r\n\r\n"; }
	std::uint64_t accept(T t=T::Http,std::uint32_t generation=1){ return port.accept(&netif,generation,t,now); }
	R receive(std::uint64_t id,const std::string& s){ return port.receive(id,now,s.data(),s.size()); }
	bool prepare(std::uint64_t id){ return port.prepare(id,[&](){ return now; },[&](std::uint8_t* p,std::size_t n){ std::memset(p,++counter,n); return true; },[&](const ManagerHttpRequest& r,const ManagerHttpPeer& p,const char* csrf,char* out,std::size_t size,std::size_t& written){ logical=p.channel; token=csrf; return ManagerHttpUi::render(r,access,p.transport,p.usbManagement,p.channel,p.generation,csrf,out,size,written)==ManagerUiResult::Ok; },[&](const ManagerHttpRequest& r,const ManagerHttpPeer& p,std::uint32_t,std::uint8_t* out,std::size_t size,std::size_t& written){ CHECK(r.post && p.channel==logical && size>=3); ++calls; std::memcpy(out,"abc",3); written=3; return ManagerHttpStatus::Ok; }); }
	bool permit(const ManagerHttpPeer& p){ CHECK(p.channel==logical); return allow; }
	S send(std::uint64_t id){ return port.send(id,now,[&](const ManagerHttpPeer& p){ return permit(p); },[&](const char* data,std::size_t size)->std::size_t{ CHECK(size<=17); if(stall){ pointer=data; offered=size; return 0; } if(pointer){ CHECK(data==pointer && size==offered); pointer=nullptr; } if(fail){ return SIZE_MAX; } const auto n=size<7?size:7; output.append(data,n); return n; }); }
	bool delivered(std::uint64_t id){ return port.delivered(id,now,[&](const ManagerHttpPeer& p){ return permit(p); }); }
	void drain(std::uint64_t id){ unsigned attempts=0; while(send(id)==S::Pending){ CHECK(++attempts<1000); } CHECK(send(id)==S::AwaitDelivery); }
	std::uint64_t open(T t=T::Http,std::uint32_t generation=1){ output.clear(); const auto id=accept(t,generation); CHECK(id && receive(id,get())==R::Ok && prepare(id)); drain(id); CHECK(output.find(token)!=std::string::npos && delivered(id)); return id; }
};
void testStream(){
	Fixture f; CHECK(!f.accept()); CHECK(f.port.syncLink(1,true) && f.access.mode()==M::Restricted && !f.accept()); CHECK(f.access.select(M::Basic,true));
	CHECK(!f.port.accept(&f.other,1,T::Http,f.now) && !f.accept(T::Http,2) && !f.accept(T::VerifiedHttps));
	const auto id=f.accept(); CHECK(id && !f.accept()); CHECK(f.receive(id+1,Fixture::get())==R::Forbidden);
	CHECK(f.receive(id,Fixture::get().substr(0,4))==R::Incomplete && !f.prepare(id)); CHECK(f.receive(id,Fixture::get().substr(4))==R::Ok && f.prepare(id) && !f.prepare(id));
	f.stall=true; CHECK(f.send(id)==S::Pending && f.output.empty()); f.stall=false; f.drain(id); CHECK(f.output.find(f.token)!=std::string::npos && f.delivered(id));
	f.port.disconnected(id); CHECK(f.closed==0); const auto next=f.accept(); CHECK(next>id && f.receive(next,f.post())==R::Ok && f.prepare(next) && f.calls==1);
	f.output.clear(); f.drain(next); CHECK(f.output.substr(f.output.size()-3)=="abc" && f.delivered(next));
	const auto pending=f.accept(); CHECK(f.receive(pending,f.post())==R::Ok && f.prepare(pending)); f.fail=true; CHECK(f.send(pending)==S::Closed && !f.delivered(pending) && f.closed==0); f.fail=false;
	const auto denied=f.accept(); CHECK(f.receive(denied,f.post())==R::Ok && f.prepare(denied)); CHECK(f.send(denied)==S::Pending); f.allow=false; CHECK(f.send(denied)==S::Closed && !f.delivered(denied));
}
void testLifetime(){
	Fixture f; CHECK(f.port.syncLink(1,true) && f.access.select(M::Secure,true)); const auto id=f.open(T::VerifiedHttps); CHECK(id && !f.accept());
	const auto next=f.accept(T::VerifiedHttps); CHECK(next && f.receive(next,"P")==R::Incomplete); f.now+=5000; CHECK(!f.port.poll(f.now) && f.closed==0);
	const auto another=f.accept(T::VerifiedHttps); CHECK(another && f.receive(another,f.post(T::VerifiedHttps))==R::Ok && f.prepare(another)); CHECK(f.send(another)==S::Pending);
	CHECK(!f.port.syncLink(1,false) && f.closed==1 && f.access.mode()==M::Restricted && f.send(another)==S::Closed);
	CHECK(f.port.syncLink(2,true) && f.access.select(M::Secure,true)); CHECK(!f.accept(T::VerifiedHttps,1)); const auto fresh=f.open(T::VerifiedHttps,2); CHECK(fresh>another);
	f.port.invalidateTransport(); CHECK(f.closed==2 && f.access.mode()==M::Restricted && !f.accept(T::Http,2));
	CHECK(f.access.select(M::Secure,true)); const auto unfinished=f.accept(T::VerifiedHttps,2); CHECK(unfinished && f.receive(unfinished,Fixture::get())==R::Ok && f.prepare(unfinished)); CHECK(!f.delivered(unfinished) && f.closed==3);
	const auto waiting=f.accept(T::VerifiedHttps,2); CHECK(waiting && f.receive(waiting,Fixture::get())==R::Ok && f.prepare(waiting)); f.drain(waiting); f.allow=false; CHECK(f.send(waiting)==S::Closed && !f.delivered(waiting) && f.closed==4); f.allow=true;
	const auto incomplete=f.accept(T::VerifiedHttps,2); CHECK(incomplete && f.receive(incomplete,Fixture::get())==R::Ok); CHECK(f.receive(incomplete,"x")==R::Invalid && !f.prepare(incomplete));
	const auto disconnected=f.accept(T::VerifiedHttps,2); CHECK(disconnected && f.receive(disconnected,Fixture::get())==R::Ok && f.prepare(disconnected)); f.drain(disconnected); f.port.disconnected(disconnected); CHECK(f.closed==5);
}
void testWrongAccess(){
	Fixture f; ManagerAccess wrong({true,false,false}); ManagerUsbHttp<> mismatched(wrong,f.exchange,&f.netif);
	CHECK(!mismatched.syncLink(1,true) && !mismatched.accept(&f.netif,1,T::Http,1));
}
int main(){ testStream(); testLifetime(); testWrongAccess(); std::cout<<"manager USB HTTP transport tests PASS\n"; }

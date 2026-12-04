#include <keycore/manager_http_router.hpp>
#include <keycore/manager_http_exchange.hpp>
#include <cstdlib>
#include <iostream>
#include <string>
using namespace keycore;
#define CHECK(x) do { if(!(x)){ std::cerr<<__LINE__<<": "<<#x<<'\n'; std::exit(1); } }while(false)
using S=ManagerHttpStatus; using T=ManagerTransport; using M=ManagerMode;
struct Route {
	unsigned calls=0,completed=0,failed=0,closed=0;
	std::uint64_t last=0;
	bool allowed=true,oversized=false,error=false;
	ManagerHttpPeer response{};
	static S dispatch(void* ctx,const ManagerHttpRequest&,const ManagerHttpPeer& p,std::uint32_t,std::uint8_t* out,std::size_t cap,std::size_t& n){
		auto& r=*static_cast<Route*>(ctx); ++r.calls; r.response=p;
		CHECK(cap>=3); std::memcpy(out,"abc",3); n=r.oversized?cap+1:3; return r.error?S::Denied:S::Ok;
	}
	static bool permit(void* ctx,const ManagerHttpPeer& p,std::uint32_t){ auto& r=*static_cast<Route*>(ctx); return r.allowed && p.connection==r.response.connection; }
	static void complete(void* ctx,std::uint64_t id,bool ok,std::uint32_t){ auto& r=*static_cast<Route*>(ctx); CHECK(id==r.response.connection); r.last=id; if(ok){ ++r.completed; }else{ ++r.failed; } r.response={}; }
	static void close(void* ctx,std::uint64_t id){ CHECK(id); ++static_cast<Route*>(ctx)->closed; }
};
struct Fixture {
	ManagerAccess access{{true,true,false}};
	Route a,b;
	ManagerHttpRoute entries[2]={{&a,[](const ManagerHttpRequest& r){ return r.path.equals("/api/v1/a") || r.path.equals("/api/v1/duplicate"); },Route::dispatch,Route::permit,Route::complete,Route::close},{&b,[](const ManagerHttpRequest& r){ return r.path.equals("/api/v1/b") || r.path.equals("/api/v1/duplicate"); },Route::dispatch,Route::permit,Route::complete,Route::close}};
	ManagerHttpRouter<2> router{access,entries}; std::uint32_t now=10;
	ManagerHttpChannel<> channel{access,"keycore.local","http://keycore.local","https://keycore.local",1024,[](void* ctx,std::uint64_t id){ auto& f=*static_cast<Fixture*>(ctx); f.router.channelClosed(id,f.now); },this};
	ManagerHttpExchange<> exchange{channel};
	std::string token; ManagerHttpPeer peer{}; ManagerHttpView view{};
	Fixture(){ CHECK(access.select(M::Basic,true)); }
	bool prepare(std::uint64_t id,const std::string& raw){
		CHECK(exchange.begin(id,T::Http,true,now) && exchange.append(id,now,raw.data(),raw.size())==ManagerHttpResult::Ok);
		return exchange.prepare(id,[&](){ return now; },[](std::uint8_t* p,std::size_t n){ std::memset(p,0x11,n); return true; },[&](const ManagerHttpRequest&,const ManagerHttpPeer& p,const char* csrf,char* out,std::size_t cap,std::size_t& n){ peer=p; token=csrf; return router.beginUi(p) && ManagerHttpResponse::header(S::Ok,0,nullptr,out,cap,n); },[&](const ManagerHttpRequest& r,const ManagerHttpPeer& p,std::uint32_t t,std::uint8_t* out,std::size_t cap,std::size_t& n){ peer=p; return router.dispatch(r,p,t,out,cap,n); });
	}
	bool send(std::uint64_t id){ return exchange.view(id,now,[&](const ManagerHttpPeer& p){ return router.permit(p,now); },view); }
	std::string post(const char* path){ return std::string("POST /api/v1/")+path+" HTTP/1.1\r\nHost: keycore.local\r\nOrigin: http://keycore.local\r\nContent-Length: 0\r\nContent-Type: application/octet-stream\r\nX-KeyCore-CSRF: "+token+"\r\n\r\n"; }
	bool finish(std::uint64_t id,bool ok){ const bool delivered=exchange.finish(id,now,ok); return router.responseComplete(id,ok && delivered,now); }
	void open(){ CHECK(prepare(1,"GET / HTTP/1.1\r\nHost: keycore.local\r\n\r\n") && send(1) && finish(1,true)); }
	std::string wire(){ return {view.data,view.size}; }
	void request(std::uint64_t id,const char* path){ CHECK(prepare(id,post(path))); }
};
void testDispatch(){
	Fixture f; f.open(); f.request(2,"a"); CHECK(f.a.calls==1 && !f.b.calls && f.send(2) && f.wire().find("abc")!=std::string::npos);
	auto stale=f.peer; stale.connection=1; CHECK(!f.router.permit(stale,f.now) && !f.router.responseComplete(1,true,f.now) && f.send(2));
	CHECK(f.finish(2,true) && f.a.completed==1 && !f.router.responseComplete(2,true,f.now));
	f.request(3,"b"); CHECK(f.send(3) && f.finish(3,true) && f.b.completed==1);
	f.request(4,"duplicate"); CHECK(f.send(4) && f.wire().find("500 Internal Server Error")!=std::string::npos && f.finish(4,true) && f.a.calls==1 && f.b.calls==1);
	f.request(5,"unknown"); CHECK(f.send(5) && f.wire().find("404 Not Found")!=std::string::npos && f.finish(5,true));
	f.a.error=true; f.request(6,"a"); CHECK(f.send(6) && f.wire().find("403 Forbidden")!=std::string::npos && f.wire().find("abc")==std::string::npos && f.finish(6,true) && f.a.failed==1);
	f.a.error=false; f.a.oversized=true; f.request(7,"a"); CHECK(f.send(7) && f.wire().find("500 Internal Server Error")!=std::string::npos && f.finish(7,true) && f.a.failed==2 && f.a.completed==1);
	CHECK(!f.router.beginUi(f.peer));
}
void testRevocation(){
	Fixture f; f.open(); f.request(2,"a"); f.a.allowed=false; CHECK(!f.router.permit(f.peer,f.now)); f.a.allowed=true;
	CHECK(!f.send(2) && !f.finish(2,true) && f.a.failed==1 && !f.a.completed);
	f.request(3,"b"); CHECK(f.send(3)); f.exchange.close(); CHECK(f.b.failed==1 && f.a.closed==1 && f.b.closed==1 && !f.router.responseComplete(3,true,f.now));
}
int main(){ testDispatch(); testRevocation(); std::cout<<"manager HTTP router PASS\n"; }

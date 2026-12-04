#include <keycore/manager_http_exchange.hpp>
#include <keycore/manager_http_ui.hpp>
#include <cstdlib>
#include <iostream>
#include <string>
using namespace keycore;
#define CHECK(x) do { if(!(x)){ std::cerr<<__LINE__<<": "<<#x<<'\n'; std::exit(1); } }while(false)
using S=ManagerHttpStatus;
using R=ManagerHttpResult;
struct Fixture {
	ManagerAccess access{{true,true,false}};
	unsigned closed=0, calls=0;
	std::uint32_t now=0;
	bool permit=true, expire=false, renderFail=false;
	ManagerHttpStatus status=S::Ok;
	std::size_t length=3;
	ManagerHttpChannel<> channel{access,"keycore.local","http://keycore.local","https://keycore.local",1024,[](void* ctx,std::uint64_t){ ++static_cast<Fixture*>(ctx)->closed; },this};
	ManagerHttpExchange<> exchange{channel};
	ManagerHttpView response;
	const char* previous=nullptr;
	const char* requestBody=nullptr; std::size_t requestSize=0;
	std::uint64_t logical=0;
	std::uint8_t counter=0;
	std::string token;
	bool begin(std::uint64_t c){ return exchange.begin(c,ManagerTransport::Http,true,now); }
	R send(std::uint64_t c,const std::string& s){ return exchange.append(c,now,s.data(),s.size()); }
	bool prepare(std::uint64_t c){
		return exchange.prepare(c,[&](){ return now; },[&](std::uint8_t* p,std::size_t n){ std::memset(p,++counter,n); return true; },[&](const ManagerHttpRequest& req,const ManagerHttpPeer& peer,const char* csrf,char* out,std::size_t capacity,std::size_t& written){
			logical=peer.channel; token=csrf; if(renderFail){ return false; }
			return ManagerHttpUi::render(req,access,peer.transport,peer.usbManagement,peer.channel,peer.generation,csrf,out,capacity,written)==ManagerUiResult::Ok;
		},[&](const ManagerHttpRequest& req,const ManagerHttpPeer& peer,std::uint32_t,std::uint8_t* out,std::size_t capacity,std::size_t& written){
			++calls; CHECK(req.post && peer.channel==logical && peer.usbManagement && peer.generation==access.generation());
			requestBody=req.body.data; requestSize=req.body.size; CHECK(req.body.equals("secret-test"));
			if(!req.path.equals("/api/v1/test")){ return S::NotFound; }
			CHECK(capacity>=3); std::memcpy(out,"abc",3); written=length; if(expire){ now+=5000; } return status;
		});
	}
	bool view(std::uint64_t c){ return exchange.view(c,now,[&](const ManagerHttpPeer& peer){ CHECK(peer.channel==logical); return permit; },response); }
	std::string text(){ return std::string(response.data,response.size); }
	void open(std::uint64_t c){ CHECK(begin(c) && send(c,"GET / HTTP/1.1\r\nHost: keycore.local\r\n\r\n")==R::Ok && prepare(c) && view(c)); CHECK(text().find(token)!=std::string::npos); CHECK(exchange.finish(c,now,true)); }
	std::string post(const char* path="/api/v1/test"){ return std::string("POST ")+path+" HTTP/1.1\r\nHost: keycore.local\r\nOrigin: http://keycore.local\r\nContent-Length: 11\r\nContent-Type: application/octet-stream\r\nX-KeyCore-CSRF: "+token+"\r\n\r\nsecret-test"; }
	void request(std::uint64_t c,const char* path="/api/v1/test"){ CHECK(begin(c) && send(c,post(path))==R::Ok && prepare(c)); CHECK(requestBody && requestSize==11); checkWipe(requestBody,requestSize); }
	void checkWipe(const char* p,std::size_t n){ for(std::size_t i=0;i<n;++i){ CHECK(p[i]==0); } }
};
void testExchange(){
	Fixture f; CHECK(f.access.select(ManagerMode::Basic,true));
	CHECK(f.begin(1) && f.send(1,f.post())==R::Forbidden && !f.prepare(1) && f.calls==0);
	f.open(2); f.request(3); CHECK(!f.prepare(3) && f.calls==1 && !f.view(4) && f.view(3));
	CHECK(f.text().find("Content-Length: 3\r\n")!=std::string::npos && f.text().substr(f.response.size-3)=="abc");
	const auto* p=f.response.data; const auto n=f.response.size;
	CHECK(!f.exchange.finish(4,f.now,true) && f.exchange.finish(3,f.now,true)); f.checkWipe(p,n);
	f.status=S::Denied; f.request(4); CHECK(f.view(4) && f.text().find("HTTP/1.1 403 Forbidden\r\n")==0 && f.text().find("abc")==std::string::npos); CHECK(f.exchange.finish(4,f.now,true));
	f.status=S::Ok; f.length=99999; f.request(5); CHECK(f.view(5) && f.text().find("HTTP/1.1 500 Internal Server Error\r\n")==0 && f.text().find("abc")==std::string::npos); CHECK(f.exchange.finish(5,f.now,true));
	f.status=static_cast<S>(201); f.length=0; f.request(6); CHECK(f.view(6) && f.text().find("HTTP/1.1 500 Internal Server Error\r\n")==0); CHECK(f.exchange.finish(6,f.now,true));
	f.status=S::Ok; f.length=3; f.request(7,"/api/v1/unknown"); CHECK(f.view(7) && f.text().find("HTTP/1.1 404 Not Found\r\n")==0); CHECK(f.exchange.finish(7,f.now,true));
	f.request(8); CHECK(f.view(8)); p=f.response.data; f.permit=false; CHECK(!f.view(8) && !f.response.data && !f.exchange.finish(8,f.now,true)); f.checkWipe(p,n);
	f.permit=true; f.request(9); CHECK(f.view(9)); p=f.response.data; f.exchange.connectionClosed(9); f.checkWipe(p,n); CHECK(!f.view(9) && f.closed==0);
	f.request(10); CHECK(f.view(10)); p=f.response.data; f.now+=5000; CHECK(!f.view(10)); f.checkWipe(p,n);
	f.request(11); CHECK(f.view(11)); p=f.response.data; f.access.connectionChanged(); CHECK(!f.view(11) && f.closed==1); f.checkWipe(p,n);
}
void testFailure(){
	Fixture f; CHECK(f.access.select(ManagerMode::Basic,true));
	const std::string get="GET / HTTP/1.1\r\nHost: keycore.local\r\n\r\n";
	f.renderFail=true; CHECK(f.begin(1) && f.send(1,get)==R::Ok && !f.prepare(1) && f.closed==1); f.renderFail=false;
	CHECK(f.begin(2) && f.send(2,get)==R::Ok && f.prepare(2) && f.view(2)); const auto* p=f.response.data; const auto n=f.response.size;
	CHECK(f.exchange.finish(2,f.now,false) && f.closed==2); f.checkWipe(p,n);
	f.open(3); f.expire=true; CHECK(f.begin(4) && f.send(4,f.post())==R::Ok && !f.prepare(4) && f.calls==1 && !f.view(4));
	f.expire=false; f.request(5); CHECK(f.view(5)); f.exchange.close(); CHECK(f.closed==3 && !f.view(5));
}
int main(){ testExchange(); testFailure(); std::cout<<"manager HTTP exchange tests PASS\n"; }

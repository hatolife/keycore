#include <keycore/manager_http_channel.hpp>
#include <cstdlib>
#include <iostream>
#include <string>
#include <vector>
using namespace keycore;
#define CHECK(x) do { if(!(x)){ std::cerr<<__LINE__<<": "<<#x<<'\n'; std::exit(1); } }while(false)
using R=ManagerHttpResult;
using T=ManagerTransport;
struct Fixture {
	ManagerAccess access{{true,true,true}};
	std::vector<std::uint64_t> closed;
	ManagerHttpChannel<> channel;
	explicit Fixture(bool navigation=false):channel(access,"keycore.local","http://keycore.local","https://keycore.local",1024,[](void* ctx,std::uint64_t id){ static_cast<Fixture*>(ctx)->closed.push_back(id); },this,navigation){}
	std::uint8_t counter=0;
	bool rngFail=false,zero=false;
	ManagerHttpRequest request;
	ManagerHttpPeer peer;
	const char* csrf=nullptr;
	bool take(std::uint64_t c,std::uint32_t now){ return channel.take(c,now,[&](std::uint8_t* p,std::size_t n){ ++counter; for(std::size_t i=0;i<n;++i){ p[i]=zero?0:counter; } return !rngFail; },request,peer,csrf); }
	bool begin(std::uint64_t c,std::uint32_t now,T t=T::Http){ return channel.begin(c,t,true,now); }
	R send(std::uint64_t c,std::uint32_t now,const std::string& s){ return channel.append(c,now,s.data(),s.size()); }
	static std::string get(){ return "GET / HTTP/1.1\r\nHost: keycore.local\r\n\r\n"; }
	static std::string post(const std::string& token,const char* origin="http://keycore.local"){ return std::string("POST /api/v1/keymap HTTP/1.1\r\nHost: keycore.local\r\nOrigin: ")+origin+"\r\nContent-Length: 0\r\nContent-Type: application/octet-stream\r\nX-KeyCore-CSRF: "+token+"\r\n\r\n"; }
	std::string open(std::uint64_t c,std::uint32_t now,T t=T::Http){ CHECK(begin(c,now,t)); CHECK(send(c,now,get())==R::Ok); CHECK(take(c,now) && csrf && !request.post && peer.channel && peer.usbManagement && peer.generation==access.generation() && peer.transport==t && peer.connection==c); std::string token=csrf; CHECK(channel.finish(c,true)); return token; }
};
void testBasic(){
	Fixture f;
	CHECK(!f.begin(1,0)); CHECK(f.access.select(ManagerMode::Basic,true));
	CHECK(!f.channel.begin(1,T::Http,false,0) && !f.begin(1,0,T::VerifiedHttps) && !f.begin(1,0,T::ConfigHid));
	CHECK(f.begin(1,0) && f.send(1,0,Fixture::post(std::string(32,'0')))==R::Forbidden && !f.take(1,0));
	const auto token=f.open(2,1); const auto id=f.peer.channel; CHECK(token=="01010101010101010101010101010101");
	f.channel.connectionClosed(2); CHECK(f.closed.empty());
	CHECK(!f.begin(2,2) && f.begin(3,2) && !f.begin(4,2));
	CHECK(f.send(4,2,Fixture::post(token))==R::Forbidden);
	const auto p=Fixture::post(token); CHECK(f.send(3,2,p.substr(0,7))==R::Incomplete); CHECK(f.send(3,2,p.substr(7))==R::Ok);
	CHECK(f.take(3,2) && f.request.post && !f.csrf && f.peer.channel==id && f.peer.connection==3); CHECK(!f.take(3,2) && !f.peer.connection); CHECK(f.channel.finish(3,true));
	CHECK(f.begin(4,3) && f.send(4,3,Fixture::get())==R::Ok && !f.take(4,3) && !f.csrf && !f.peer.channel);
	CHECK(f.begin(5,4) && f.send(5,4,Fixture::post(std::string(32,'f')))==R::Forbidden);
	CHECK(f.begin(6,5) && f.send(6,5,Fixture::post(token,"http://evil.local"))==R::Forbidden);
	CHECK(f.begin(7,6) && f.send(7,6,Fixture::post(token))==R::Ok && f.take(7,6) && f.peer.channel==id && f.peer.connection==7); CHECK(f.channel.finish(7,false));
	CHECK(f.closed.empty()); f.channel.close(); CHECK(f.closed.size()==1 && f.closed[0]==id); f.channel.close(); CHECK(f.closed.size()==1);
	const auto token2=f.open(8,7); CHECK(token2!=token && f.peer.channel!=id);
	CHECK(f.begin(9,8) && f.send(9,8,Fixture::post(token))==R::Forbidden);
}
void testLifetime(){
	Fixture f; CHECK(f.access.select(ManagerMode::Secure,true));
	const auto token=f.open(1,0xfffffff0u,T::VerifiedHttps); const auto id=f.peer.channel;
	CHECK(!f.begin(2,16,T::Http)); CHECK(f.begin(2,16,T::VerifiedHttps)); CHECK(f.send(2,16,Fixture::post(token,"https://keycore.local"))==R::Ok && f.take(2,16) && f.channel.finish(2,true));
	CHECK(f.channel.poll(300015) && f.closed.empty()); CHECK(f.channel.poll(300016) && f.closed.size()==1 && f.closed[0]==id);
	const auto t2=f.open(3,300017,T::VerifiedHttps); CHECK(f.begin(4,300018,T::VerifiedHttps)); CHECK(f.send(4,300018,Fixture::post(t2,"https://keycore.local"))==R::Ok);
	f.access.connectionChanged(); CHECK(!f.take(4,300018) && f.closed.size()==2 && !f.begin(5,300018,T::VerifiedHttps));
	CHECK(f.access.select(ManagerMode::Secure,true)); f.open(5,300019,T::VerifiedHttps); CHECK(!f.channel.poll(300018) && f.closed.size()==3);
	const auto t3=f.open(6,300020,T::VerifiedHttps); std::uint64_t c=7;
	for(std::uint32_t now=500020;now<2100020;now+=200000,++c){ CHECK(f.begin(c,now,T::VerifiedHttps) && f.send(c,now,Fixture::post(t3,"https://keycore.local"))==R::Ok && f.take(c,now) && f.channel.finish(c,true)); }
	CHECK(f.channel.poll(2100020) && f.closed.size()==4);
}
void testFailure(){
	Fixture f; CHECK(f.access.select(ManagerMode::Basic,true));
	f.rngFail=true; CHECK(f.begin(1,0) && f.send(1,0,Fixture::get())==R::Ok && !f.take(1,0) && !f.csrf);
	f.rngFail=false; f.zero=true; CHECK(f.begin(2,1) && f.send(2,1,Fixture::get())==R::Ok && !f.take(2,1)); f.zero=false;
	CHECK(f.begin(3,2) && f.send(3,2,Fixture::get())==R::Ok && f.take(3,2)); const auto* old=f.csrf; CHECK(f.channel.finish(3,false) && f.closed.size()==1 && old[0]==0);
	CHECK(f.begin(4,3) && f.send(4,3,Fixture::get())==R::Ok && f.take(4,3)); f.channel.connectionClosed(4); CHECK(f.closed.size()==2);
	CHECK(f.begin(5,4) && f.send(5,4,Fixture::get())==R::Ok && f.take(5,4)); CHECK(f.channel.poll(5004) && f.closed.size()==3);
	const auto token=f.open(6,5005); CHECK(f.begin(7,5006) && f.send(7,5006,"P")==R::Incomplete); CHECK(f.channel.poll(10006) && f.closed.size()==3);
	CHECK(f.begin(8,10007) && f.send(8,10007,Fixture::post(token))==R::Ok && f.take(8,10007) && f.channel.finish(8,true));
}
void testNavigation(){
	const std::string history="GET /history HTTP/1.1\r\nHost: keycore.local\r\n\r\n";
	Fixture disabled; CHECK(disabled.access.select(ManagerMode::Basic,true));
	CHECK(disabled.begin(1,0) && disabled.send(1,0,history)==R::Forbidden);
	Fixture f(true); CHECK(f.access.select(ManagerMode::Basic,true));
	const auto token=f.open(1,0); const auto old=f.peer.channel;
	auto close=Fixture::post(token); close.replace(close.find("/keymap"),7,"/ui-close");
	CHECK(f.begin(2,1) && f.send(2,1,history)==R::Ok && !f.take(2,1));
	CHECK(f.begin(3,2) && f.send(3,2,close)==R::Ok && f.take(3,2) && f.channel.finish(3,false) && f.closed.empty());
	auto bad=close; bad.replace(bad.find(token),token.size(),std::string(32,'f'));
	CHECK(f.begin(4,3) && f.send(4,3,bad)==R::Forbidden && f.closed.empty());
	CHECK(f.begin(5,4) && f.send(5,4,close)==R::Ok && f.take(5,4) && f.channel.finish(5,true)); CHECK(f.closed.size()==1 && f.closed[0]==old);
	CHECK(f.begin(6,5) && f.send(6,5,history)==R::Ok && f.take(6,5) && f.request.path.equals("/history") && f.peer.channel!=old && f.csrf!=token && f.channel.finish(6,true));
	CHECK(f.begin(7,6) && f.send(7,6,close)==R::Forbidden);
	CHECK(f.access.mode()==ManagerMode::Basic);
	Fixture secure(true); CHECK(secure.access.select(ManagerMode::Secure,true)); CHECK(secure.begin(1,0,T::VerifiedHttps) && secure.send(1,0,history)==R::Forbidden);
}
int main(){ testBasic(); testLifetime(); testFailure(); testNavigation(); std::cout<<"manager HTTP channel tests PASS\n"; }

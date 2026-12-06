#include <keycore/manager_http_history_ui.hpp>
#include <keycore/manager_http_exchange.hpp>
#include <manager_http_history_read.hpp>
#include <cstdlib>
#include <iostream>
#include <string>
using namespace keycore;
#define CHECK(x) do { if(!(x)){ std::cerr<<__LINE__<<": "<<#x<<'\n'; std::exit(1); } }while(false)
using R=ManagerHttpResult;
struct Store {
	std::uint8_t revision=7;
	void diagnostic(ConfigPacket& p){ const std::uint8_t data[]={3,3,3,0,1,1,10,48,revision,0,0,0}; std::copy_n(data,12,p.begin()+4); }
	std::uint8_t entryDiagnostic(const ConfigPacket& req,ConfigPacket& p){
		if(req[4]!=revision || req[5] || req[6] || req[7] || req[8]){ return 7; }
		p[4]=revision; p[10]=1; p[14]=3; p[15]=3; return 0;
	}
	std::uint8_t entryName(const ConfigPacket& req,ConfigPacket& p){
		if(req[4]!=revision || req[5] || req[6] || req[7] || req[8]){ return 7; }
		p[4]=revision; if(!req[9]){ p[8]='A'; p[9]='B'; p[10]='C'; } return 0;
	}
};
template<std::size_t Capacity> struct Fixture {
	ManagerAccess access{{true,false,false}};
	ManagerOwnerSession owner{access}; ManagerWriteCoordinator coordinator{access,owner};
	Store store; ManagerHttpHistoryRead<Store> read{store,access,owner,coordinator};
	const ManagerHttpRoute routes[1]={read.route()}; ManagerHttpRouter<1> router{access,routes};
	std::uint32_t now=1; std::uint64_t id=0; std::string token; unsigned closed=0;
	ManagerHttpChannel<> channel{access,"keycore.local","http://keycore.local","https://keycore.local",16,[](void* ctx,std::uint64_t ch){ auto& self=*static_cast<Fixture*>(ctx); ++self.closed; self.router.channelClosed(ch,self.now); },this};
	ManagerHttpExchange<5120,Capacity> exchange{channel};
	bool prepare(){
		return exchange.prepare(id,[&](){ return now; },[](std::uint8_t* p,std::size_t n){ std::memset(p,0x12,n); return true; },[&](const ManagerHttpRequest& r,const ManagerHttpPeer& p,const char* csrf,char* out,std::size_t cap,std::size_t& n){ token=csrf; return router.beginUi(p) && ManagerHttpHistoryUi::render(r,access,p.transport,p.usbManagement,p.channel,p.generation,csrf,out,cap,n)==ManagerUiResult::Ok; },[&](const ManagerHttpRequest& r,const ManagerHttpPeer& p,std::uint32_t t,std::uint8_t* out,std::size_t cap,std::size_t& n){ return router.dispatch(r,p,t,out,cap,n); });
	}
	R send(const std::string& request){ ++id; CHECK(exchange.begin(id,ManagerTransport::Http,true,now)); return exchange.append(id,now,request.data(),request.size()); }
	bool view(ManagerHttpView& v){ return exchange.view(id,now,[&](const ManagerHttpPeer& p){ return router.permit(p,now); },v); }
	bool finish(bool delivered){ const bool ok=router.responseComplete(id,delivered,now); exchange.finish(id,now,delivered && ok); return ok; }
	bool open(){ CHECK(send("GET / HTTP/1.1\r\nHost: keycore.local\r\n\r\n")==R::Ok); return prepare(); }
	R post(ConfigPacket p,bool csrf=true){ const std::string req="POST /api/v1/history-diagnostic HTTP/1.1\r\nHost: keycore.local\r\nOrigin: http://keycore.local\r\nContent-Length: 16\r\nContent-Type: application/octet-stream\r\nX-KeyCore-CSRF: "+(csrf?token:std::string(32,'0'))+"\r\n\r\n"; return send(req+std::string(reinterpret_cast<const char*>(p.data()),p.size())); }
};
void testDelivery(){
	Fixture<12288> f; CHECK(f.access.select(ManagerMode::Basic,true)); CHECK(f.open()); ManagerHttpView v; CHECK(f.view(v)); CHECK(v.size>5120 && std::string(v.data,v.size).find(f.token)!=std::string::npos && f.finish(true));
	ConfigPacket req{1,20,1}; CHECK(f.post(req,false)==R::Forbidden && !f.prepare());
	CHECK(f.post(req)==R::Ok && f.prepare() && f.view(v)); CHECK(std::string(v.data,v.size).find("Content-Length: 16\r\n")!=std::string::npos); CHECK(std::memcmp(v.data+v.size-16,req.data(),3)==0 && static_cast<unsigned char>(v.data[v.size-4])==7); CHECK(f.finish(true));
	req={1,21,2,0,7}; CHECK(f.post(req)==R::Ok && f.prepare() && f.view(v)); CHECK(static_cast<unsigned char>(v.data[v.size-2])==3); CHECK(f.finish(true));
	req={1,22,3,0,7}; CHECK(f.post(req)==R::Ok && f.prepare() && f.view(v)); CHECK(std::memcmp(v.data+v.size-8,"ABC",3)==0); CHECK(f.finish(true));
	req={1,20,4}; CHECK(f.post(req)==R::Ok && f.prepare() && f.view(v)); const char* bytes=v.data; const auto size=v.size; ++f.store.revision; CHECK(!f.view(v) && !v.data && !f.finish(false)); for(std::size_t i=0;i<size;++i){ CHECK(bytes[i]==0); }
	CHECK(f.post(req)==R::Ok && f.prepare() && f.view(v)); f.access.stop(); CHECK(!f.view(v) && !v.data && f.closed==1);
}
void testSmall(){ Fixture<5120> f; CHECK(f.access.select(ManagerMode::Basic,true)); CHECK(!f.open() && f.closed==1); }
int main(){ testDelivery(); testSmall(); std::cout<<"Manager history UI delivery PASS\n"; }

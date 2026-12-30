#include "../keycore/auth/transport/manager_client_exchange.hpp"
#include <cstdlib>
#include <iostream>
#include <string>
using namespace keycore;
#define CHECK(x) do { if(!(x)){ std::cerr<<__LINE__<<": "<<#x<<'\n'; std::exit(1); } }while(false)
using R=ManagerClientRegistry<2>; using H=ManagerHttpResult; using S=ManagerClientSend; using O=ManagerOperation; using K=ManagerClientResource;
std::string request(const char* path="/api/v1/paired-otp",std::uint64_t record=7,const char* origin="https://keycore.test",const char* token="1234567890abcdef1234567890abcdef"){
	std::string s=std::string("POST ")+path+" HTTP/1.1\r\nHost: keycore.test\r\nOrigin: "+origin+"\r\nX-KeyCore-CSRF: "+token+"\r\nContent-Type: application/octet-stream\r\nContent-Length: 16\r\n\r\n";
	for(auto n:{std::uint64_t(1),record}){ for(unsigned i=0;i<8;++i){ s.push_back(static_cast<char>(n>>(8*i))); } } return s;
}
void testExchange(){
	ManagerAccess access({true,true,true}); CHECK(access.select(ManagerMode::Paired,true)); ManagerClientExchange<2> exchange(access);
	ManagerClientFingerprint a{}; a[0]=1; auto image=R::initial(); R::Image next{}; CHECK(R::add(image,a,K::OtpCode,7,next)); image=next;
	ManagerClientPeer peer{a,0,access.generation(),ManagerTransport::PairedEncrypted}; std::uint32_t t=1; bool linked=true; std::uint64_t leaseId=9; unsigned reads=0;
	auto now=[&](){ return t; }; auto live=[&](const ManagerClientPeer& p){ return linked && p.fingerprint==a; }; auto load=[&](R::Image& out){ out=image; return true; }; auto lease=[&](const ManagerClientPeer&,K,std::uint64_t){ return leaseId; };
	auto begin=[&](){ ++peer.channel; return exchange.begin(peer,t,{"keycore.test","https://keycore.test","1234567890abcdef1234567890abcdef",16},live,load); };
	auto append=[&](const std::string& s){ return exchange.append(t,s.data(),s.size(),live); };
	auto read=[&](O op,std::uint64_t id,std::uint8_t* out,std::size_t capacity,std::size_t& n,auto guard){ ++reads; CHECK(op==O::ReadOtpCode && id==7 && capacity>=6 && guard()); std::memcpy(out,"123456",6); n=6; return true; };
	auto execute=[&](){ return exchange.execute(now,live,load,lease,read); };
	CHECK(begin()); auto valid=request(); CHECK(append(valid.substr(0,10))==H::Incomplete && append(valid.substr(10))==H::Ok); CHECK(execute() && reads==1);
	const std::uint8_t* previous=nullptr; std::size_t remaining=0; std::string output;
	auto pending=[&](const std::uint8_t* p,std::size_t n,std::size_t& count){ previous=p; remaining=n; count=0; return S::Pending; };
	CHECK(exchange.step(now,live,load,lease,pending)==S::Pending);
	auto send=[&](const std::uint8_t* p,std::size_t n,std::size_t& count){ if(previous){ CHECK(previous==p && remaining==n); previous=nullptr; } count=std::min<std::size_t>(n,17); output.append(reinterpret_cast<const char*>(p),count); return S::Written; };
	while(!exchange.awaitingDelivery()){ CHECK(exchange.step(now,live,load,lease,send)==S::Written); }
	CHECK(output.find("Cache-Control: no-store\r\n")!=std::string::npos && output.substr(output.size()-6)=="123456"); CHECK(exchange.permitDelivery(now,live,load,lease)); CHECK(exchange.complete(true,now,live,load,lease)); CHECK(!exchange.complete(true,now,live,load,lease));
	for(const auto& s:{request("/api/v1/paired-password"),request("/api/v1/raw-ctap"),request("/api/v1/paired-otp",8),request("/api/v1/paired-otp",7,"https://other.test"),request("/api/v1/paired-otp",7,"https://keycore.test","00000000000000000000000000000000"),valid+"x"}){ CHECK(begin()); append(s); CHECK(!execute() && reads==1); }
	CHECK(begin() && append(valid)==H::Ok && execute()); CHECK(exchange.step(now,live,load,lease,pending)==S::Pending); leaseId=10; CHECK(!exchange.permitDelivery(now,live,load,lease)); CHECK(!exchange.complete(true,now,live,load,lease)); previous=nullptr;
	CHECK(begin() && append(valid)==H::Ok && execute()); CHECK(R::revoke(image,1,next)); image=next; CHECK(exchange.step(now,live,load,lease,send)==S::Failed); CHECK(!begin());
	CHECK(R::add(image,a,K::OtpCode,7,next)); image=next; CHECK(begin() && append(valid)==H::Ok && execute()); t+=5000; CHECK(!exchange.permitDelivery(now,live,load,lease));
	CHECK(begin() && append(valid)==H::Ok); CHECK(!exchange.execute(now,live,load,lease,[&](O,std::uint64_t,std::uint8_t*,std::size_t,std::size_t&,auto){ linked=false; return true; })); linked=true;
	CHECK(begin() && append(valid)==H::Ok && execute()); CHECK(exchange.step(now,live,load,lease,[](const std::uint8_t*,std::size_t n,std::size_t& count){ count=n+1; return S::Written; })==S::Failed);
	for(const auto& code:{std::string("12345"),std::string("1234567"),std::string("123456789"),std::string("12345x"),std::string("1234567\0",8)}){
		CHECK(begin() && append(valid)==H::Ok);
		CHECK(!exchange.execute(now,live,load,lease,[&](O,std::uint64_t,std::uint8_t* out,std::size_t capacity,std::size_t& n,auto guard){ CHECK(capacity>=code.size() && guard()); std::copy(code.begin(),code.end(),out); n=code.size(); return true; }));
		CHECK(!exchange.permitDelivery(now,live,load,lease));
	}
	CHECK(begin() && append(valid)==H::Ok);
	CHECK(exchange.execute(now,live,load,lease,[](O,std::uint64_t,std::uint8_t* out,std::size_t capacity,std::size_t& n,auto guard){ CHECK(capacity>=8 && guard()); std::memcpy(out,"01234567",8); n=8; return true; }));
	output.clear(); while(!exchange.awaitingDelivery()){ CHECK(exchange.step(now,live,load,lease,send)==S::Written); }
	CHECK(output.substr(output.size()-8)=="01234567" && exchange.complete(true,now,live,load,lease));
	// 保存先の照合中に起きた失効は、照合の開始時刻だけでは検出できない。
	for(unsigned trial=0;trial<8;++trial){
		t=0xfffffff0u;
		const auto original=image;
		ManagerClientScope registration;
		CHECK(R::find(image,a,registration));
		CHECK(begin() && append(valid)==H::Ok && execute());
		unsigned deliveries=0;
		auto all=[&](const std::uint8_t*,std::size_t n,std::size_t& count){ ++deliveries; count=n; return S::Written; };
		auto changed=[&](const ManagerClientPeer&,K,std::uint64_t){
			switch(trial%4){
			case 0: t+=5000; break;
			case 1: linked=false; break;
			case 2: CHECK(R::revoke(image,registration.client,next)); image=next; break;
			case 3: --t; break;
			}
			return leaseId;
		};
		if(trial<4){
			CHECK(exchange.step(now,live,load,changed,all)==S::Failed && !deliveries);
		}else{
			CHECK(exchange.step(now,live,load,lease,all)==S::Written && deliveries==1);
			CHECK(!exchange.complete(true,now,live,load,changed));
		}
		linked=true; image=original;
		CHECK(!exchange.awaitingDelivery() && !exchange.permitDelivery(now,live,load,lease));
	}
	t=0xfffffff0u;
	CHECK(begin() && append(valid)==H::Ok && execute());
	while(!exchange.awaitingDelivery()){ CHECK(exchange.step(now,live,load,lease,send)==S::Written); }
	CHECK(exchange.complete(true,now,live,load,[&](const ManagerClientPeer&,K,std::uint64_t){ t+=4999; return leaseId; }));
}
int main(){ testExchange(); std::cout<<"manager client exchange PASS\n"; }

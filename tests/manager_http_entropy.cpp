#include <keycore/manager_http_entropy.hpp>
#include <keycore/manager_http_slot.hpp>
#include <cstdlib>
#include <iostream>
#include <string>
using namespace keycore;
#define CHECK(x) do { if(!(x)){ std::cerr<<__LINE__<<": "<<#x<<'\n'; std::exit(1); } }while(false)
using R=ManagerEntropyResult;
void testEntropy(){
	ManagerAccess access({true,true,true}); unsigned calls=0; bool accept=true;
	auto sink=[&](const std::uint8_t* data,std::size_t size){ CHECK(size==64 && data[0]==0 && data[63]==0xff); ++calls; return accept; };
	ManagerHttpPolicy policy{"keycore.local","http://keycore.local","0123456789abcdef0123456789abcdef",64};
	std::string body(64,'\0'); body[63]=static_cast<char>(0xff);
	const std::string request="POST /api/v1/entropy-supplement HTTP/1.1\r\nHost: keycore.local\r\nOrigin: http://keycore.local\r\nContent-Length: 64\r\nContent-Type: application/octet-stream\r\nX-KeyCore-CSRF: 0123456789abcdef0123456789abcdef\r\n\r\n"+body;
	ManagerHttpRequest parsed{};
	CHECK(ManagerHttp::parse(request.data(),request.size(),policy,parsed)==ManagerHttpResult::Ok);
	auto evidence=[&](ManagerTransport transport){ return ManagerEvidence{transport,false,false,false,false,access.generation()}; };
	auto run=[&](ManagerTransport transport,bool usb=true,std::uint64_t channel=1){ return managerHttpEntropy(parsed,access,evidence(transport),usb,channel,sink); };
	CHECK(run(ManagerTransport::Http)==R::Denied && calls==0);
	CHECK(access.select(ManagerMode::Basic,true));
	CHECK(run(ManagerTransport::Http,false)==R::Denied && run(ManagerTransport::Http,true,0)==R::Denied);
	CHECK(run(ManagerTransport::ConfigHid)==R::Denied && run(ManagerTransport::VerifiedHttps)==R::Denied);
	CHECK(run(ManagerTransport::Http)==R::Ok && calls==1);
	const auto original=parsed; parsed.body.size=63; CHECK(run(ManagerTransport::Http)==R::Invalid); parsed.body.size=65; CHECK(run(ManagerTransport::Http)==R::Invalid); parsed.body={nullptr,64}; CHECK(run(ManagerTransport::Http)==R::Invalid); parsed=original;
	accept=false; CHECK(run(ManagerTransport::Http)==R::Unavailable && calls==2); accept=true;
	const auto stale=evidence(ManagerTransport::Http); CHECK(access.select(ManagerMode::Secure,true));
	CHECK(managerHttpEntropy(parsed,access,stale,true,1,sink)==R::Denied);
	CHECK(run(ManagerTransport::Http)==R::Denied && run(ManagerTransport::VerifiedHttps)==R::Ok && calls==3);
	CHECK(access.select(ManagerMode::Paired,true)); CHECK(run(ManagerTransport::PairedEncrypted)==R::Denied);
	CHECK(access.select(ManagerMode::Basic,true));
	ManagerHttpSlot<1024> slot;
	CHECK(slot.begin(7,access.generation(),100,policy)); CHECK(slot.append(7,access.generation(),101,request.data(),request.size()-1)==ManagerHttpResult::Incomplete);
	CHECK(slot.append(7,access.generation(),102,request.data()+request.size()-1,1)==ManagerHttpResult::Ok);
	CHECK(slot.take(7,access.generation(),103,parsed));
	CHECK(run(ManagerTransport::Http,true,7)==R::Ok && calls==4); CHECK(slot.finish(7));
	auto wrong=request; wrong.replace(wrong.find("Origin: http://keycore.local"),std::string("Origin: http://keycore.local").size(),"Origin: http://evil.local");
	CHECK(ManagerHttp::parse(wrong.data(),wrong.size(),policy,parsed)!=ManagerHttpResult::Ok && calls==4);
}
int main(){ testEntropy(); std::cout<<"manager entropy tests PASS\n"; }

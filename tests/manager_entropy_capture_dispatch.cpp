#include "manager_entropy_capture_dispatch.hpp"
#include <cstdlib>
#include <iostream>
#include <string>
using namespace keycore;
#define CHECK(x) do { if(!(x)){ std::cerr<<__LINE__<<": "<<#x<<'\n'; std::exit(1); } }while(false)
namespace { bool blocked=false,accept=true; unsigned starts=0,finishes=0,cancels=0,mixes=0; }
extern "C" bool keycore_entropy_capture_begin(){ if(blocked || !accept){ return false; } blocked=true; ++starts; return true; }
extern "C" bool keycore_entropy_capture_finish(){ ++finishes; return accept; }
extern "C" void keycore_entropy_capture_cancel(){ ++cancels; }
extern "C" bool keycore_entropy_capture_blocked(){ return blocked; }
extern "C" int keycore_rng_supplement(const std::uint8_t*,std::size_t size){ CHECK(size==64); ++mixes; return 0; }
using R=ManagerEntropyResult; using T=ManagerTransport;
void testCapture(){
	ManagerAccess access({true,true,true}); ManagerOwnerSession owner(access); ManagerEntropyCapture capture(access,owner); ManagerHttpSlot<1024> slot;
	const ManagerHttpPolicy policy{"keycore.local","https://keycore.local","0123456789abcdef0123456789abcdef",64};
	std::uint32_t now=0;
	auto run=[&](const char* op,T transport=T::VerifiedHttps,std::uint64_t channel=7,unsigned length=0){ const auto gen=access.generation(); const std::string message=std::string("POST /api/v1/entropy-")+op+" HTTP/1.1\r\nHost: keycore.local\r\nOrigin: https://keycore.local\r\nContent-Type: application/octet-stream\r\nX-KeyCore-CSRF: 0123456789abcdef0123456789abcdef\r\nContent-Length: "+std::to_string(length)+"\r\n\r\n"+std::string(length,'x'); CHECK(slot.begin(channel,gen,++now,policy)); CHECK(slot.append(channel,gen,++now,message.data(),message.size())==ManagerHttpResult::Ok); return capture.dispatch(slot,{transport,true,false,false,false,gen},true,channel,++now); };
	auto login=[&](){ const auto id=owner.beginLogin(7,T::VerifiedHttps,++now); CHECK(id && owner.complete(7,id,true,++now)); };
	CHECK(run("capture-begin")==R::Denied); CHECK(access.select(ManagerMode::Basic,true)); CHECK(run("capture-begin",T::Http)==R::Denied); CHECK(run("supplement",T::Http,7,64)==R::Ok && mixes==1);
	CHECK(access.select(ManagerMode::Secure,true)); CHECK(run("capture-begin")==R::Denied); login();
	CHECK(run("capture-begin",T::Http)==R::Denied); CHECK(run("capture-begin",T::VerifiedHttps,7,1)==R::Invalid);
	CHECK(run("capture-begin")==R::Ok && starts==1); CHECK(run("capture-begin")==R::Unavailable);
	CHECK(run("capture-finish",T::VerifiedHttps,8)==R::Denied && finishes==0); CHECK(run("capture-finish")==R::Ok && finishes==1); CHECK(run("capture-finish")==R::Denied); blocked=false;
	CHECK(run("capture-begin")==R::Ok); CHECK(run("capture-cancel")==R::Ok && cancels==1); blocked=false;
	CHECK(run("capture-begin")==R::Ok); owner.lock(); capture.poll(++now); CHECK(cancels==2); blocked=false;
	login(); CHECK(run("capture-begin")==R::Ok); capture.channelClosed(8); CHECK(cancels==2); capture.channelClosed(7); CHECK(cancels==3); blocked=false;
	CHECK(run("capture-begin")==R::Ok); CHECK(access.select(ManagerMode::Basic,true)); capture.poll(++now); CHECK(cancels==4 && starts==5); blocked=false;
}
int main(){ testCapture(); std::cout<<"Manager entropy capture authorization PASS\n"; }

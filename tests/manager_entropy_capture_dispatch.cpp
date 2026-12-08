#include "manager_entropy_capture_dispatch.hpp"
#include <keycore/manager_http_exchange.hpp>
#include <keycore/manager_http_ui.hpp>
#include <array>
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
void testExchange(){
	ManagerAccess access({true,true,false}); ManagerOwnerSession owner(access); ManagerEntropyCapture capture(access,owner);
	ManagerHttpChannel<> channel(access,"keycore.local","http://keycore.local","https://keycore.local",64,[](void* ctx,std::uint64_t id){ static_cast<ManagerEntropyCapture*>(ctx)->channelClosed(id); },&capture);
	ManagerHttpExchange<> exchange(channel);
	std::uint32_t now=1; std::uint64_t connection=0,logical=0; std::string csrf; T transport=T::Http;
	using S=ManagerHttpStatus;
	auto prepare=[&](){ return exchange.prepare(connection,[&](){ return now; },[](std::uint8_t* p,std::size_t n){ std::memset(p,1,n); return true; },[&](const ManagerHttpRequest& r,const ManagerHttpPeer& p,const char* token,char* out,std::size_t cap,std::size_t& written){ logical=p.channel; csrf=token; return ManagerHttpUi::render(r,access,p.transport,p.usbManagement,p.channel,p.generation,token,out,cap,written)==ManagerUiResult::Ok; },[&](const ManagerHttpRequest& r,const ManagerHttpPeer& p,std::uint32_t time,std::uint8_t*,std::size_t,std::size_t& written){
		written=0; switch(capture.handle(r,p,time)){ case R::Ok: return S::Ok; case R::Denied: return S::Denied; case R::Invalid: return S::Invalid; case R::Unavailable: return S::Busy; default: return S::NotFound; }
	}); };
	auto run=[&](const std::string& request,const char* status){ CHECK(exchange.begin(++connection,transport,true,++now)); CHECK(exchange.append(connection,now,request.data(),request.size())==ManagerHttpResult::Ok && prepare()); CHECK(!prepare()); ManagerHttpView response; CHECK(exchange.view(connection,now,[](const ManagerHttpPeer&){ return true; },response)); CHECK(std::string(response.data,response.size).find(status)==0); CHECK(exchange.finish(connection,now,true)); };
	auto get=[&](){ run("GET / HTTP/1.1\r\nHost: keycore.local\r\n\r\n","HTTP/1.1 200"); };
	auto post=[&](const char* op,unsigned size=0){ const char* origin="http://keycore.local"; if(transport==T::VerifiedHttps){ origin="https://keycore.local"; } return std::string("POST /api/v1/entropy-")+op+" HTTP/1.1\r\nHost: keycore.local\r\nOrigin: "+origin+"\r\nContent-Type: application/octet-stream\r\nX-KeyCore-CSRF: "+csrf+"\r\nContent-Length: "+std::to_string(size)+"\r\n\r\n"+std::string(size,'x'); };
	const auto previousMixes=mixes,previousStarts=starts,previousCancels=cancels;
	CHECK(access.select(ManagerMode::Basic,true)); get(); run(post("supplement",64),"HTTP/1.1 200"); CHECK(mixes==previousMixes+1);
	run(post("capture-begin"),"HTTP/1.1 403"); CHECK(starts==previousStarts);
	CHECK(access.select(ManagerMode::Secure,true)); transport=T::VerifiedHttps; get(); run(post("capture-begin"),"HTTP/1.1 403");
	const auto login=owner.beginLogin(logical,transport,++now); CHECK(login && owner.complete(logical,login,true,++now));
	run(post("capture-begin"),"HTTP/1.1 200"); CHECK(starts==previousStarts+1 && blocked);
	exchange.close(); CHECK(cancels==previousCancels+1); blocked=false;
}
void testRouter(){
	ManagerAccess access({true,true,false}); ManagerOwnerSession owner(access); ManagerEntropyCapture capture(access,owner);
	const ManagerHttpRoute routes[]={capture.route()}; ManagerHttpRouter<1> router(access,routes); using S=ManagerHttpStatus;
	std::uint32_t now=1; std::uint64_t connection=0; ManagerHttpPeer peer{7,0,T::Http,true,0}; std::array<std::uint8_t,64> bytes{}; std::size_t written=99;
	auto request=[&](const char* path,unsigned size=0){ peer.generation=access.generation(); peer.connection=++connection; const ManagerHttpRequest req{true,{path,std::strlen(path)},{reinterpret_cast<const char*>(bytes.data()),size}}; const auto result=router.dispatch(req,peer,++now,nullptr,0,written); CHECK(!written); return result; };
	auto complete=[&](bool ok){ return router.responseComplete(peer.connection,ok,++now); };
	auto login=[&](){ const auto id=owner.beginLogin(peer.channel,T::VerifiedHttps,++now); CHECK(id && owner.complete(peer.channel,id,true,++now)); };
	const char* begin="/api/v1/entropy-capture-begin"; const char* finish="/api/v1/entropy-capture-finish"; const char* abort="/api/v1/entropy-capture-cancel"; const char* supplement="/api/v1/entropy-supplement";
	const auto beforeStarts=starts,beforeMixes=mixes,beforeCancels=cancels,beforeFinishes=finishes;
	CHECK(request(supplement,64)==S::Denied && !complete(false)); CHECK(access.select(ManagerMode::Basic,true));
	CHECK(request(supplement,64)==S::Ok && router.permit(peer,++now) && complete(true) && mixes==beforeMixes+1);
	CHECK(request(begin)==S::Denied); complete(true); CHECK(starts==beforeStarts);
	CHECK(access.select(ManagerMode::Secure,true)); peer.transport=T::VerifiedHttps; CHECK(request(begin)==S::Denied); complete(true); login();
	CHECK(request(begin)==S::Ok && router.permit(peer,++now)); CHECK(!complete(false) && cancels==beforeCancels+1); blocked=false;
	CHECK(request(begin)==S::Ok && complete(true)); CHECK(request(finish)==S::Ok && complete(true) && finishes==beforeFinishes+1); blocked=false;
	CHECK(request(begin)==S::Ok && complete(true)); CHECK(request(abort)==S::Ok && complete(true) && cancels==beforeCancels+2); blocked=false;
	CHECK(request(begin)==S::Ok); owner.lock(); CHECK(!router.permit(peer,++now)); CHECK(!complete(true) && cancels==beforeCancels+3); blocked=false;
	login(); CHECK(request(begin)==S::Ok && complete(true)); router.channelClosed(8,++now); CHECK(cancels==beforeCancels+3); router.channelClosed(7,++now); CHECK(cancels==beforeCancels+4); blocked=false;
	CHECK(request(begin)==S::Ok); CHECK(access.select(ManagerMode::Basic,true)); CHECK(!router.permit(peer,++now)); CHECK(!complete(true) && cancels==beforeCancels+5); blocked=false;
	CHECK(starts==beforeStarts+6);
}
int main(){ testCapture(); testExchange(); testRouter(); std::cout<<"Manager entropy capture authorization PASS\n"; }

#include "manager_entropy_supplement_route.hpp"
#include <array>
#include <cstdlib>
#include <iostream>
using namespace keycore;
#define CHECK(x) do { if(!(x)){ std::cerr<<__LINE__<<": "<<#x<<'\n'; std::exit(1); } }while(false)
namespace { bool accept=true; unsigned mixes=0; }
extern "C" int keycore_rng_supplement(const std::uint8_t* data,std::size_t size){ CHECK(data && size==64); ++mixes; return accept?0:-1; }
void testRoute(){
	using S=ManagerHttpStatus; using T=ManagerTransport;
	ManagerAccess access({true,true,true}); const ManagerHttpRoute routes[]={managerEntropySupplementRoute(access)}; ManagerHttpRouter<1> router(access,routes);
	std::uint32_t now=1; std::uint64_t connection=0; ManagerHttpPeer peer{7,0,T::Http,true,0}; std::array<char,64> bytes{}; std::size_t written=99;
	auto request=[&](const char* path,unsigned size=64){ peer.generation=access.generation(); peer.connection=++connection; const ManagerHttpRequest req{true,{path,std::strlen(path)},{bytes.data(),size}}; const auto result=router.dispatch(req,peer,++now,nullptr,0,written); CHECK(!written); return result; };
	auto complete=[&](bool ok){ return router.responseComplete(peer.connection,ok,++now); };
	const char* supplement="/api/v1/entropy-supplement";
	CHECK(request(supplement)==S::Denied && !complete(false) && mixes==0);
	CHECK(access.select(ManagerMode::Basic,true));
	for(const char* path:{"/api/v1/entropy-capture-begin","/api/v1/entropy-capture-finish","/api/v1/entropy-capture-cancel"}){ CHECK(request(path,0)==S::NotFound); complete(true); }
	CHECK(request(supplement,63)==S::Invalid && mixes==0); complete(false);
	CHECK(request(supplement)==S::Ok && mixes==1); auto wrong=peer; ++wrong.connection; CHECK(!router.permit(wrong,++now)); CHECK(router.permit(peer,++now) && complete(true) && !complete(true));
	accept=false; CHECK(request(supplement)==S::Busy && mixes==2); complete(false); accept=true;
	CHECK(request(supplement)==S::Ok && mixes==3); CHECK(access.select(ManagerMode::Secure,true)); CHECK(!router.permit(peer,++now) && !complete(true));
	CHECK(request(supplement)==S::Denied && mixes==3); complete(false); peer.transport=T::VerifiedHttps;
	for(const char* path:{"/api/v1/entropy-capture-begin","/api/v1/entropy-capture-finish","/api/v1/entropy-capture-cancel"}){ CHECK(request(path,0)==S::NotFound); complete(true); }
	CHECK(!access.admit(ManagerOperation::CaptureEntropy,{T::VerifiedHttps,true,true,true,false,access.generation()}));
	CHECK(request(supplement)==S::Ok && mixes==4); router.channelClosed(peer.channel,++now); CHECK(!complete(true));
	peer.usbManagement=false; CHECK(request(supplement)==S::Denied && mixes==4); complete(false);
	peer.usbManagement=true; CHECK(access.select(ManagerMode::Paired,true)); peer.transport=T::PairedEncrypted; CHECK(request(supplement)==S::Denied && mixes==4);
}
int main(){ testRoute(); std::cout<<"Manager entropy supplement route PASS\n"; }

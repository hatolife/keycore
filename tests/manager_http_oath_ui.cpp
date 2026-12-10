#include <keycore/manager_http_secure_owner_page.hpp>
#include <keycore/manager_http_oath_ui.hpp>
#include <array>
#include <cstdlib>
#include <iostream>
#include <string>
using namespace keycore;
#define CHECK(x) do { if(!(x)){ std::cerr<<__LINE__<<": "<<#x<<'\n'; std::exit(1); } }while(false)
using T=ManagerTransport; using M=ManagerMode; using H=ManagerHttpStatus;
struct Port { bool trusted=true; std::uint32_t clock(){ return 5; } bool secureReady(){ return trusted; } bool random(std::uint8_t*,std::size_t){ return true; } };
struct Route {
	unsigned calls=0,closed=0,failed=0; bool accepted=true;
	ManagerHttpRoute route(){ return {this,[](const ManagerHttpRequest&){return true;},[](void* p,const ManagerHttpRequest&,const ManagerHttpPeer&,std::uint32_t,std::uint8_t*,std::size_t,std::size_t& n){ ++static_cast<Route*>(p)->calls; n=0; return H::Ok; },[](void* p,const ManagerHttpPeer&,std::uint32_t){return static_cast<Route*>(p)->accepted;},[](void* p,std::uint64_t,bool ok,std::uint32_t){if(!ok){++static_cast<Route*>(p)->failed;}},[](void* p,std::uint64_t){++static_cast<Route*>(p)->closed;}}; }
};
void testPage(){
	ManagerAccess access({true,true,false}); Port port; Route enroll,auth,vault,recover,oath;
	using Page=ManagerHttpSecureOwnerPage<Port,ManagerHttpOathUi>;
	Page page(access,port,enroll.route(),auth.route(),vault.route(),recover.route(),oath.route());
	Page missing(access,port,enroll.route(),auth.route(),vault.route(),recover.route());
	ManagerHttpSecureOwnerPage<Port> normal(access,port,enroll.route(),auth.route(),vault.route(),recover.route(),oath.route());
	const char csrf[]="0123456789abcdef0123456789abcdef"; std::array<char,5120> prefix{}; ManagerHttpView tail{}; std::size_t n=0;
	ManagerHttpPeer peer{1,access.generation(),T::Http,true,1}; ManagerHttpRequest get{false,{"/",1},{}};
	auto render=[&](auto& p){ return p.render(get,peer,csrf,prefix.data(),prefix.size(),n,&tail); };
	CHECK(access.select(M::Basic,true)); peer.generation=access.generation(); CHECK(!render(page));
	CHECK(access.select(M::Secure,true)); peer.generation=access.generation(); CHECK(!render(page)); peer.transport=T::VerifiedHttps;
	CHECK(!render(missing)); CHECK(render(normal)); CHECK(std::string(tail.data,tail.size).find("id=\"oath\"")==std::string::npos); normal.responseComplete(peer.connection,true);
	CHECK(render(page)); const std::string response=std::string(prefix.data(),n)+std::string(tail.data,tail.size); page.responseComplete(peer.connection,true);
	const auto pos=response.find("\r\n\r\n"); CHECK(pos!=std::string::npos && response.find("Content-Length: "+std::to_string(response.size()-pos-4)+"\r\n")!=std::string::npos);
	CHECK(response.find("id=\"oath\"")!=std::string::npos && response.find(manager_oath_ui_detail::hash)!=std::string::npos && response.find("Cache-Control: no-store")!=std::string::npos);
	auto call=[&](auto& p,const char* path){ ++peer.connection; const auto status=p.api({true,{path,std::strlen(path)},{}},peer,5,nullptr,0,n); p.responseComplete(peer.connection,true); return status; };
	CHECK(call(normal,"/api/v1/oath-list")==H::NotFound && oath.calls==0);
	for(const auto* path:{"/api/v1/oath-list","/api/v1/oath-prepare","/api/v1/oath-auth-begin","/api/v1/oath-commit","/api/v1/oath-cancel"}){ CHECK(call(page,path)==H::Ok); }
	CHECK(oath.calls==5 && call(page,"/api/v1/oath-export")==H::NotFound && oath.calls==5);
	CHECK(call(page,"/api/v1/owner-authenticate")==H::Ok && auth.calls==1);
	port.trusted=false; CHECK(call(page,"/api/v1/oath-list")==H::Denied && oath.calls==5); port.trusted=true;
	page.channelClosed(peer.channel); CHECK(oath.closed==1);
}
// OATHと履歴復元を選択した場合の製品向け合成境界。通常版を有効にする構成ではない。
struct ProductUi:ManagerHttpOathUi { static constexpr bool HistoryRestoreEnabled=true; };
struct ProductPort:Port {
	bool oathReady=false, restoreReady=false;
	bool oathProductReady(){ return oathReady; }
	bool historyRestoreProductReady(){ return restoreReady; }
};

void testProductAdmission(){
	ManagerAccess access({true,true,false}); ProductPort port; Route enroll,auth,vault,recover,oath,restore;
	using Page=ManagerHttpProductOwnerPage<ProductPort,ProductUi>;
	const char* oathPath="/api/v1/oath-list";
	const char* restorePath="/api/v1/history-restore-prepare";
	const char csrf[]="0123456789abcdef0123456789abcdef"; std::array<char,5120> prefix{}; ManagerHttpView tail{}; std::size_t n=0;
	CHECK(access.select(M::Secure,true)); ManagerHttpPeer peer{1,access.generation(),T::VerifiedHttps,true,1};
	auto submit=[&](auto& page,const char* path){ ++peer.connection; return page.api({true,{path,std::strlen(path)},{}},peer,5,nullptr,0,n); };
	auto render=[&](auto& page){ return page.render({false,{"/",1},{}},peer,csrf,prefix.data(),prefix.size(),n,&tail); };
	auto legacy=oath.route(); legacy.matches=[](const ManagerHttpRequest& r){ return !r.path.equals("/api/v1/oath-feature-status") && !r.path.equals("/api/v1/oath-feature-lock"); };
	auto onlyLock=oath.route(); onlyLock.matches=[](const ManagerHttpRequest& r){ return !r.path.equals("/api/v1/oath-feature-status"); };
	Page page(access,port,enroll.route(),auth.route(),vault.route(),recover.route(),oath.route(),{},{},restore.route());
	Page withoutRestore(access,port,enroll.route(),auth.route(),vault.route(),recover.route(),oath.route());
	Page legacyProduct(access,port,enroll.route(),auth.route(),vault.route(),recover.route(),legacy,{},{},restore.route());
	ManagerHttpSecureOwnerPage<Port,ManagerHttpOathUi> partialEvaluation(access,port,enroll.route(),auth.route(),vault.route(),recover.route(),onlyLock);
	CHECK(!render(page) && !n && !tail.size && submit(page,oathPath)==H::Denied);
	port.oathReady=true; CHECK(submit(page,restorePath)==H::Denied);
	port.restoreReady=true; port.trusted=false; CHECK(submit(page,oathPath)==H::Denied); port.trusted=true;
	CHECK(!render(withoutRestore) && !render(legacyProduct) && !render(partialEvaluation) && !oath.calls && !restore.calls);
	CHECK(render(page) && n && tail.size); page.responseComplete(peer.connection,true);
	CHECK(submit(page,oathPath)==H::Ok && oath.calls==1 && page.permit(peer));
	port.oathReady=false; CHECK(!page.permit(peer)); port.oathReady=true; CHECK(!page.permit(peer));
	page.responseComplete(peer.connection,true); CHECK(oath.failed==1);
	CHECK(submit(page,restorePath)==H::Ok && restore.calls==1);
	port.restoreReady=false; page.responseComplete(peer.connection,true); CHECK(restore.failed==1);
	CHECK(submit(page,restorePath)==H::Denied);
	page.channelClosed(peer.channel); CHECK(oath.closed==1 && restore.closed==1);
}

struct RestoreOnlyUi:ManagerHttpOwnerUi { static constexpr bool HistoryRestoreEnabled=true; };
struct RestoreOnlyPort:Port {
	bool restoreReady=false;
	bool historyRestoreProductReady(){ return restoreReady; }
};

void testProductWithoutOath(){
	ManagerAccess access({true,true,false}); Port baseline; RestoreOnlyPort port; Route enroll,auth,vault,recover,oath,restore;
	ManagerHttpProductOwnerPage<Port,ManagerHttpOwnerUi> ownerPage(access,baseline,enroll.route(),auth.route(),vault.route(),recover.route(),oath.route(),{},{},restore.route());
	ManagerHttpProductOwnerPage<RestoreOnlyPort,RestoreOnlyUi> restorePage(access,port,enroll.route(),auth.route(),vault.route(),recover.route(),oath.route(),{},{},restore.route());
	CHECK(access.select(M::Secure,true)); ManagerHttpPeer peer{1,access.generation(),T::VerifiedHttps,true,1}; std::size_t n=0;
	auto call=[&](auto& page,const char* path){ ++peer.connection; const auto status=page.api({true,{path,std::strlen(path)},{}},peer,5,nullptr,0,n); page.responseComplete(peer.connection,true); return status; };
	CHECK(call(ownerPage,"/api/v1/owner-recovery-prepare")==H::Ok && recover.calls==1);
	CHECK(call(ownerPage,"/api/v1/history-restore-prepare")==H::NotFound && !restore.calls);
	CHECK(call(restorePage,"/api/v1/history-restore-prepare")==H::Denied && !restore.calls);
	port.restoreReady=true;
	CHECK(call(restorePage,"/api/v1/history-restore-prepare")==H::Ok && restore.calls==1);
	CHECK(call(restorePage,"/api/v1/oath-list")==H::NotFound && !oath.calls);
	CHECK(call(restorePage,"/api/v1/owner-recovery-prepare")==H::Ok && recover.calls==2);
}

int main(){ testPage(); testProductAdmission(); testProductWithoutOath(); std::cout<<"OATH secure page PASS\n"; }

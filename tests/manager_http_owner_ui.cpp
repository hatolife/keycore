#include <keycore/manager_http_secure_owner_page.hpp>
#include <keycore/manager_http_passkey_ui.hpp>
#include <keycore/manager_http_inventory_ui.hpp>
#include <keycore/manager_http_change_ui.hpp>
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
void testChangePage(){
	ManagerAccess access({true,true,false}); Port port; Route enroll,auth,vault,recover,change;
	using Ui=ManagerHttpChangeUi;
	using Page=ManagerHttpSecureOwnerPage<Port,Ui>;
	Page missing(access,port,enroll.route(),auth.route(),vault.route(),recover.route());
	Page page(access,port,enroll.route(),auth.route(),vault.route(),recover.route(),{},{},{},{},{},{},change.route());
	ManagerHttpProductOwnerPage<Port,Ui> production(access,port,enroll.route(),auth.route(),vault.route(),recover.route(),{},{},{},{},{},{},change.route());
	const char csrf[]="0123456789abcdef0123456789abcdef"; std::array<char,5120> prefix{}; ManagerHttpView tail{}; std::size_t n=0;
	CHECK(access.select(M::Secure,true)); ManagerHttpPeer peer{1,access.generation(),T::VerifiedHttps,true,1};
	ManagerHttpRequest get{false,{"/",1},{}};
	auto render=[&](auto& service){return service.render(get,peer,csrf,prefix.data(),prefix.size(),n,&tail);};
	CHECK(!render(missing) && !render(production));
	CHECK(render(page) && std::string(tail.data,tail.size).find("mountCredentialChange")!=std::string::npos);
	CHECK(page.permit(peer)); page.responseComplete(peer.connection,true);
	std::array<std::uint8_t,40> out{};
	auto call=[&](const char* path){ ++peer.connection; return page.api({true,{path,std::strlen(path)},{}},peer,port.clock(),out.data(),out.size(),n); };
	for(unsigned i=0;i<ManagerOwnerFlow<true>::Count;++i){
		CHECK(call(ManagerOwnerFlow<true>::paths()[i])==H::Ok && change.calls==i+1 && recover.calls==0);
		page.responseComplete(peer.connection,true);
	}
	CHECK(call("/api/v1/owner-change-all")==H::NotFound); page.responseComplete(peer.connection,true);
	CHECK(call("/api/v1/owner-recovery-begin")==H::Ok && recover.calls==1 && change.calls==7);
	port.trusted=false; CHECK(!page.permit(peer)); page.responseComplete(peer.connection,false);
	page.channelClosed(1); CHECK(change.closed==1);
	port.trusted=true; CHECK(access.select(M::Basic,true)); peer.transport=T::Http; peer.generation=access.generation();
	CHECK(call("/api/v1/owner-change-prepare")==H::Denied && change.calls==7);
}
void testPage(bool emit){
	ManagerAccess access({true,true,false}); Port port; Route enroll,auth,vault,recover; ManagerHttpSecureOwnerPage<Port> page(access,port,enroll.route(),auth.route(),vault.route(),recover.route());
	const char csrf[]="0123456789abcdef0123456789abcdef"; std::array<char,5120> prefix{}; ManagerHttpView tail{}; std::size_t n=0;
	ManagerHttpPeer peer{1,access.generation(),T::Http,true,1}; ManagerHttpRequest get{false,{"/",1},{}};
	auto render=[&](){return page.render(get,peer,csrf,prefix.data(),prefix.size(),n,&tail);};
	CHECK(!render() && !n && !tail.size); CHECK(access.select(M::Basic,true)); peer.generation=access.generation(); CHECK(!render()); peer.transport=T::VerifiedHttps; CHECK(!render());
	CHECK(access.select(M::Secure,true)); peer.generation=access.generation(); port.trusted=false; CHECK(!render()); port.trusted=true; peer.usbManagement=false; CHECK(!render()); peer.usbManagement=true;
	ManagerHttpSecureOwnerPage<Port> missing(access,port,enroll.route(),auth.route(),vault.route(),{}); CHECK(!missing.render(get,peer,csrf,prefix.data(),prefix.size(),n,&tail) && !n);
	CHECK(render() && n && tail.size && n<5120 && page.permit(peer)); std::string response=std::string(prefix.data(),n)+std::string(tail.data,tail.size); page.responseComplete(peer.connection,true);
	const auto pos=response.find("\r\n\r\n"); CHECK(pos!=std::string::npos && response.find("Content-Length: "+std::to_string(response.size()-pos-4)+"\r\n")!=std::string::npos);
	CHECK(response.find("Cache-Control: no-store")!=std::string::npos && response.find("connect-src 'self'")!=std::string::npos && response.find(csrf)!=std::string::npos);
	auto call=[&](const char* path){++peer.connection; return page.api({true,{path,std::strlen(path)},{}},peer,5,nullptr,0,n);};
	CHECK(call("/api/v1/owner-enrollment-prepare")==H::Ok && enroll.calls==1 && page.permit(peer)); page.responseComplete(peer.connection,true);
	CHECK(call("/api/v1/owner-authenticate")==H::Ok && auth.calls==1); port.trusted=false; CHECK(!page.permit(peer)); port.trusted=true; CHECK(!page.permit(peer)); page.responseComplete(peer.connection,true); CHECK(auth.failed==1);
	CHECK(call("/api/v1/vault-lock")==H::Ok && vault.calls==1); auto stale=peer; --stale.connection; port.trusted=false; CHECK(!page.permit(stale)); port.trusted=true; CHECK(page.permit(peer)); page.responseComplete(peer.connection,true); CHECK(!vault.failed);
	CHECK(call("/api/v1/owner-change-prepare")==H::NotFound && !recover.calls); page.responseComplete(peer.connection,true);
	CHECK(call("/api/v1/owner-recovery-prepare")==H::Ok && recover.calls==1); page.responseComplete(peer.connection,true);
	CHECK(call("/api/v1/history-commit")==H::NotFound); page.responseComplete(peer.connection,true); CHECK(enroll.calls==1 && auth.calls==1 && vault.calls==1);
	page.channelClosed(1); CHECK(enroll.closed==1 && auth.closed==1 && vault.closed==1 && recover.closed==1);
	CHECK(access.select(M::Basic,true)); peer.generation=access.generation(); CHECK(call("/api/v1/owner-authenticate")==H::Denied && auth.calls==1);
	if(emit){ std::cout<<response; }
}
// 選択されていない機能や不完全なルート表では機密操作を公開しない。
template<bool Oath> void testPasskeyPage(){
	ManagerAccess access({true,true,false}); Port port; Route enroll,auth,vault,recover,oath,passkeys;
	using Page=ManagerHttpSecureOwnerPage<Port,ManagerHttpPasskeyUi<Oath>>;
	CHECK(access.select(M::Secure,true)); ManagerHttpPeer peer{1,access.generation(),T::VerifiedHttps,true,1};
	const char csrf[]="0123456789abcdef0123456789abcdef"; std::array<char,5120> prefix{}; ManagerHttpView tail{}; std::size_t n=0;
	ManagerHttpRequest get{false,{"/",1},{}};
	auto render=[&](auto& p){ return p.render(get,peer,csrf,prefix.data(),prefix.size(),n,&tail); };
	Page missing(access,port,enroll.route(),auth.route(),vault.route(),recover.route(),oath.route()); CHECK(!render(missing) && !n);
	auto partial=passkeys.route(); partial.matches=[](const ManagerHttpRequest& r){ return !r.path.equals("/api/v1/passkeys-delete-auth-begin"); };
	Page incomplete(access,port,enroll.route(),auth.route(),vault.route(),recover.route(),oath.route(),partial); CHECK(!render(incomplete) && !n);
	ManagerHttpSecureOwnerPage<Port> normal(access,port,enroll.route(),auth.route(),vault.route(),recover.route(),oath.route(),passkeys.route());
	CHECK(render(normal)); normal.responseComplete(peer.connection,true); ++peer.connection;
	const char* path="/api/v1/passkeys-open"; CHECK(normal.api({true,{path,std::strlen(path)},{}},peer,5,nullptr,0,n)==H::NotFound && !passkeys.calls); normal.responseComplete(peer.connection,true);
	Page page(access,port,enroll.route(),auth.route(),vault.route(),recover.route(),oath.route(),passkeys.route()); ++peer.connection;
	CHECK(render(page) && n<5120 && tail.size && page.permit(peer)); std::string response(tail.data,tail.size); CHECK(response.find("mountPasskeyPanel")!=std::string::npos); page.responseComplete(peer.connection,true);
	auto call=[&](const char* op){ ++peer.connection; return page.api({true,{op,std::strlen(op)},{}},peer,5,nullptr,0,n); };
	const char* paths[]={"/api/v1/passkeys-cm-authenticate","/api/v1/passkeys-open","/api/v1/passkeys-read","/api/v1/passkeys-delete-prepare","/api/v1/passkeys-delete-auth-begin","/api/v1/passkeys-delete-commit","/api/v1/passkeys-delete-cancel"};
	for(const auto* op:paths){ CHECK(call(op)==H::Ok && page.permit(peer)); page.responseComplete(peer.connection,true); }
	CHECK(passkeys.calls==7 && !auth.calls && !enroll.calls && !vault.calls);
	CHECK(call("/api/v1/owner-authenticate")==H::Ok && auth.calls==1); page.responseComplete(peer.connection,true);
	CHECK(call("/api/v1/oath-list")== (Oath?H::Ok:H::NotFound)); page.responseComplete(peer.connection,true);
	CHECK(call("/api/v1/raw-ctap")==H::NotFound); page.responseComplete(peer.connection,true);
	CHECK(call(path)==H::Ok); port.trusted=false; CHECK(!page.permit(peer)); port.trusted=true; CHECK(!page.permit(peer)); page.responseComplete(peer.connection,true); CHECK(passkeys.failed==1);
	page.channelClosed(1); CHECK(passkeys.closed==1); CHECK(access.select(M::Basic,true)); peer.generation=access.generation(); CHECK(call(path)==H::Denied);
}
// 台帳の選択構成でも未選択経路と不完全な登録を拒否する。
template<bool Full> void testInventoryPage(){
	ManagerAccess access({true,true,false}); Port port; Route enroll,auth,vault,recover,oath,passkeys,inventory,actions;
	using Page=ManagerHttpSecureOwnerPage<Port,ManagerHttpInventoryUi<Full>>;
	CHECK(access.select(M::Secure,true)); ManagerHttpPeer peer{1,access.generation(),T::VerifiedHttps,true,1};
	const char csrf[]="0123456789abcdef0123456789abcdef"; std::array<char,5120> prefix{}; ManagerHttpView tail{}; std::size_t n=0;
	ManagerHttpRequest get{false,{"/",1},{}};
	auto render=[&](auto& p){ return p.render(get,peer,csrf,prefix.data(),prefix.size(),n,&tail); };
	Page missing(access,port,enroll.route(),auth.route(),vault.route(),recover.route(),oath.route(),passkeys.route()); CHECK(!render(missing) && !n);
	auto partial=inventory.route(); partial.matches=[](const ManagerHttpRequest& r){ return !r.path.equals("/api/v1/inventory-metadata-edit"); };
	Page incomplete(access,port,enroll.route(),auth.route(),vault.route(),recover.route(),oath.route(),passkeys.route(),partial); CHECK(!render(incomplete) && !n);
	ManagerHttpSecureOwnerPage<Port> normal(access,port,enroll.route(),auth.route(),vault.route(),recover.route(),oath.route(),passkeys.route(),inventory.route());
	const char* read="/api/v1/inventory-read"; CHECK(normal.api({true,{read,std::strlen(read)},{}},peer,5,nullptr,0,n)==H::NotFound && !inventory.calls); normal.responseComplete(peer.connection,true); ++peer.connection;
	if(Full){
		Page missingActions(access,port,enroll.route(),auth.route(),vault.route(),recover.route(),oath.route(),passkeys.route(),inventory.route());
		CHECK(!render(missingActions) && !n);
		auto partialActions=actions.route();
		partialActions.matches=[](const ManagerHttpRequest& r){ return !r.path.equals("/api/v1/inventory-action-cancel"); };
		Page partialPage(access,port,enroll.route(),auth.route(),vault.route(),recover.route(),oath.route(),passkeys.route(),inventory.route(),{},{},partialActions);
		CHECK(!render(partialPage) && !n);
	}
	Page page(access,port,enroll.route(),auth.route(),vault.route(),recover.route(),oath.route(),passkeys.route(),inventory.route(),{},{},actions.route());
	CHECK(render(page) && n<5120 && tail.size && page.permit(peer)); CHECK(std::string(tail.data,tail.size).find("mountInventoryPanel")!=std::string::npos); page.responseComplete(peer.connection,true);
	auto call=[&](const char* path){ ++peer.connection; return page.api({true,{path,std::strlen(path)},{}},peer,5,nullptr,0,n); };
	CHECK(call(read)==H::Ok && page.permit(peer)); page.responseComplete(peer.connection,true);
	CHECK(call("/api/v1/inventory-metadata-edit")==H::Ok && inventory.calls==2); page.responseComplete(peer.connection,false); CHECK(inventory.failed==1);
	CHECK(call("/api/v1/inventory-export")==H::NotFound); page.responseComplete(peer.connection,true);
	CHECK(call("/api/v1/passkeys-open")== (Full?H::Ok:H::NotFound)); page.responseComplete(peer.connection,true);
	CHECK(call("/api/v1/oath-list")== (Full?H::Ok:H::NotFound)); page.responseComplete(peer.connection,true);
	for(const auto path:{"/api/v1/inventory-import-prepare","/api/v1/inventory-recheck-prepare","/api/v1/inventory-action-auth-begin","/api/v1/inventory-action-commit","/api/v1/inventory-action-cancel"}){
		CHECK(call(path)==(Full?H::Ok:H::NotFound)); page.responseComplete(peer.connection,true);
	}
	CHECK(actions.calls==(Full?5u:0u));
	CHECK(call("/api/v1/inventory-action-physical")==H::NotFound); page.responseComplete(peer.connection,true);
	page.channelClosed(1); CHECK(actions.closed==(Full?1u:0u)); CHECK(inventory.closed==1); CHECK(access.select(M::Basic,true)); peer.generation=access.generation(); CHECK(call(read)==H::Denied);
}
// 評価用UI型でのみ単一履歴復元を選択する。製品画面や実復号Portの完成を意味しない。
struct HistoryRestoreEvalUi:ManagerHttpOwnerUi { static constexpr bool HistoryRestoreEnabled=true; };
struct GrantEvalUi:HistoryRestoreEvalUi { static constexpr bool HistoryGrantEnabled=true; };
struct GrantPort:Port {
	bool authority=false;
	bool historyRestoreProductReady(){ return true; }
	bool historyGrantReady(){ return authority; }
};
struct PolicyUi:ManagerHttpOwnerUi { static constexpr bool PresenceEnabled=true; };
struct PolicyPort:Port { bool ready=false; bool presenceProductReady(){ return ready; } };
void testProtectedPolicyPage(){
	ManagerAccess access({true,true,false}); PolicyPort port; Route enroll,auth,vault,recover,policy;
	using Page=ManagerHttpProductOwnerPage<PolicyPort,PolicyUi>;
	CHECK(access.select(M::Secure,true)); ManagerHttpPeer peer{1,access.generation(),T::VerifiedHttps,true,1}; std::size_t n=0;
	const char* paths[]={"/api/v1/fido-presence-read","/api/v1/fido-presence-prepare","/api/v1/fido-presence-auth-begin","/api/v1/fido-presence-commit","/api/v1/fido-presence-cancel"};
	auto call=[&](auto& page,const char* path){ ++peer.connection; return page.api({true,{path,std::strlen(path)},{}},peer,5,nullptr,0,n); };
	Page page(access,port,enroll.route(),auth.route(),vault.route(),recover.route(),{},{},{},{},policy.route());
	CHECK(call(page,paths[0])==H::Denied); port.ready=true;
	auto partial=policy.route(); partial.matches=[](const ManagerHttpRequest& r){ return !r.path.equals("/api/v1/fido-presence-auth-begin"); };
	Page incomplete(access,port,enroll.route(),auth.route(),vault.route(),recover.route(),{},{},{},{},partial);
	CHECK(call(incomplete,paths[0])==H::Denied);
	ManagerHttpSecureOwnerPage<PolicyPort,PolicyUi> normal(access,port,enroll.route(),auth.route(),vault.route(),recover.route(),{},{},{},{},policy.route());
	CHECK(call(normal,paths[0])==H::NotFound); normal.responseComplete(peer.connection,true); CHECK(!policy.calls);
	for(const auto* path:paths){ CHECK(call(page,path)==H::Ok && page.permit(peer)); page.responseComplete(peer.connection,true); }
	CHECK(policy.calls==5 && !enroll.calls && !auth.calls && !vault.calls && !recover.calls);
	CHECK(call(page,"/api/v1/fido-presence-raw")==H::NotFound); page.responseComplete(peer.connection,true);
	CHECK(call(page,paths[0])==H::Ok); port.ready=false; CHECK(!page.permit(peer)); port.ready=true; CHECK(!page.permit(peer)); page.responseComplete(peer.connection,true);
	CHECK(policy.failed==1); peer.transport=T::Http; CHECK(call(page,paths[0])==H::Denied);
}
void testHistoryRestorePage(){
	ManagerAccess access({true,true,false}); Port port; Route enroll,auth,vault,recover,restore;
	using Page=ManagerHttpSecureOwnerPage<Port,HistoryRestoreEvalUi>;
	CHECK(access.select(M::Secure,true)); ManagerHttpPeer peer{1,access.generation(),T::VerifiedHttps,true,1}; std::size_t n=0;
	const char* paths[]={"/api/v1/history-restore-prepare","/api/v1/history-restore-auth-begin","/api/v1/history-restore-commit","/api/v1/history-restore-status","/api/v1/history-restore-cancel"};
	auto call=[&](auto& page,const char* path,bool post=true){ ++peer.connection; return page.api({post,{path,std::strlen(path)},{}},peer,5,nullptr,0,n); };
	Page missing(access,port,enroll.route(),auth.route(),vault.route(),recover.route()); CHECK(call(missing,paths[0])==H::Denied);
	auto partial=restore.route(); partial.matches=[](const ManagerHttpRequest& r){ return !r.path.equals("/api/v1/history-restore-status"); };
	Page incomplete(access,port,enroll.route(),auth.route(),vault.route(),recover.route(),{},{},{},partial); CHECK(call(incomplete,paths[0])==H::Denied);
	ManagerHttpSecureOwnerPage<Port> normal(access,port,enroll.route(),auth.route(),vault.route(),recover.route(),{},{},{},restore.route()); CHECK(call(normal,paths[0])==H::NotFound); normal.responseComplete(peer.connection,true); CHECK(!restore.calls);
	Page page(access,port,enroll.route(),auth.route(),vault.route(),recover.route(),{},{},{},restore.route());
	const char* grantPath="/api/v1/history-restore-grant";
	CHECK(call(page,grantPath)==H::NotFound); page.responseComplete(peer.connection,true);
	CHECK(call(normal,grantPath)==H::NotFound); normal.responseComplete(peer.connection,true);
	{
		GrantPort trusted; Route grant;
		using Granted=ManagerHttpProductOwnerPage<GrantPort,GrantEvalUi>;
		Granted missingGrant(access,trusted,enroll.route(),auth.route(),vault.route(),recover.route(),{},{},{},restore.route());
		Granted selected(access,trusted,enroll.route(),auth.route(),vault.route(),recover.route(),{},{},{},restore.route(),{},{},{},grant.route());
		CHECK(call(selected,grantPath)==H::Denied && !grant.calls);
		trusted.authority=true; CHECK(call(missingGrant,grantPath)==H::Denied);
		CHECK(call(selected,grantPath)==H::Ok && selected.permit(peer));
		trusted.authority=false; CHECK(!selected.permit(peer)); trusted.authority=true; CHECK(!selected.permit(peer));
		selected.responseComplete(peer.connection,true); CHECK(grant.failed==1);
		CHECK(call(selected,"/api/v1/history-restore-key")==H::NotFound); selected.responseComplete(peer.connection,true);
		CHECK(grant.calls==1 && !restore.calls);
	}
	for(const auto* path:paths){ CHECK(call(page,path)==H::Ok && page.permit(peer)); page.responseComplete(peer.connection,true); }
	CHECK(restore.calls==5 && !enroll.calls && !auth.calls && !vault.calls && !recover.calls);
	CHECK(call(page,"/api/v1/history-restore-raw")==H::NotFound); page.responseComplete(peer.connection,true); CHECK(call(page,paths[0],false)==H::Denied);
	CHECK(call(page,paths[0])==H::Ok); port.trusted=false; CHECK(!page.permit(peer)); port.trusted=true; CHECK(!page.permit(peer)); page.responseComplete(peer.connection,true); CHECK(restore.failed==1);
	page.channelClosed(1); CHECK(restore.closed==1);
	peer.usbManagement=false; CHECK(call(page,paths[0])==H::Denied); peer.usbManagement=true;
	peer.transport=T::Http; CHECK(call(page,paths[0])==H::Denied); peer.transport=T::VerifiedHttps;
	CHECK(access.select(M::Basic,true)); peer.generation=access.generation(); CHECK(call(page,paths[0])==H::Denied && restore.calls==6);
}
int main(int argc,char** argv){ const bool emit=argc==2 && std::string(argv[1])=="--response"; testPage(emit); if(!emit){ testChangePage(); testPasskeyPage<false>(); testPasskeyPage<true>(); testInventoryPage<false>(); testInventoryPage<true>(); testHistoryRestorePage(); testProtectedPolicyPage(); std::cout<<"secure owner page PASS\n"; } }

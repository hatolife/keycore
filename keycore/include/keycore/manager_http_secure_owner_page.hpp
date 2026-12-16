#pragma once
#include <keycore/manager_http_owner_ui.hpp>
#include <keycore/manager_owner_flow.hpp>
#include <type_traits>
namespace keycore {
// 個体信頼確立済みのPortからのみ利用する。Basicページや一般機密操作を登録しない。
template<class Port,class Ui=ManagerHttpOwnerUi,bool Product=false> class ManagerHttpSecureOwnerPage {
	ManagerAccess& access_;
	Port& port_;
	static bool enrollment(const ManagerHttpRequest& r){ return r.post && (r.path.equals("/api/v1/owner-enrollment-prepare") || r.path.equals("/api/v1/owner-enrollment-begin") || r.path.equals("/api/v1/owner-enrollment-confirm") || r.path.equals("/api/v1/owner-enrollment-commit") || r.path.equals("/api/v1/owner-enrollment-status") || r.path.equals("/api/v1/owner-enrollment-cancel")); }
	using Recovery=ManagerOwnerFlow<false>;
	using Change=ManagerOwnerFlow<true>;
	static bool authentication(const ManagerHttpRequest& r){ return r.post && (r.path.equals("/api/v1/owner-login-begin") || r.path.equals("/api/v1/owner-authenticate") || r.path.equals("/api/v1/owner-logout")); }
	static bool vault(const ManagerHttpRequest& r){ return r.post && (r.path.equals("/api/v1/vault-unlock") || r.path.equals("/api/v1/vault-lock")); }
	static ManagerHttpRoute restrictRoute(ManagerHttpRoute r,bool (*matches)(const ManagerHttpRequest&),const char* const* paths,std::size_t count){
		if(!r.context || !r.matches || !r.dispatch || !r.permit || !r.complete || !r.closed){ return {}; }
		for(std::size_t i=0;i<count;++i){ if(!r.matches({true,{paths[i],std::strlen(paths[i])},{}})){ return {}; } }
		r.matches=matches; return r;
	}
	static ManagerHttpRoute enrollRoute(ManagerHttpRoute r){ const char* paths[]={"/api/v1/owner-enrollment-prepare","/api/v1/owner-enrollment-begin","/api/v1/owner-enrollment-confirm","/api/v1/owner-enrollment-commit","/api/v1/owner-enrollment-status","/api/v1/owner-enrollment-cancel"}; return restrictRoute(r,enrollment,paths,6); }
	static ManagerHttpRoute authRoute(ManagerHttpRoute r){ const char* paths[]={"/api/v1/owner-login-begin","/api/v1/owner-authenticate","/api/v1/owner-logout"}; return restrictRoute(r,authentication,paths,3); }
	static ManagerHttpRoute vaultRoute(ManagerHttpRoute r){ const char* paths[]={"/api/v1/vault-unlock","/api/v1/vault-lock"}; return restrictRoute(r,vault,paths,2); }
	static ManagerHttpRoute recoveryRoute(ManagerHttpRoute r){ return restrictRoute(r,Recovery::matches,Recovery::paths(),Recovery::Count); }
	static ManagerHttpRoute changeRoute(ManagerHttpRoute r){ return restrictRoute(r,Change::matches,Change::paths(),Change::Count); }
	static bool oath(const ManagerHttpRequest& r){ return r.post && (r.path.equals("/api/v1/oath-list") || r.path.equals("/api/v1/oath-prepare") || r.path.equals("/api/v1/oath-auth-begin") || r.path.equals("/api/v1/oath-commit") || r.path.equals("/api/v1/oath-cancel")); }
	static bool oathWithBindings(const ManagerHttpRequest& r){ return oath(r) || (r.post && r.path.equals("/api/v1/oath-bindings")); }
	static bool oathWithFeature(const ManagerHttpRequest& r){ return oathWithBindings(r) || (r.post && (r.path.equals("/api/v1/oath-feature-status") || r.path.equals("/api/v1/oath-feature-lock"))); }
	// 旧評価用の未割当サービスを維持し、対応するサービスにだけ割当一覧を公開する。
	static ManagerHttpRoute oathRoute(ManagerHttpRoute r){
		const char* paths[]={"/api/v1/oath-list","/api/v1/oath-prepare","/api/v1/oath-auth-begin","/api/v1/oath-commit","/api/v1/oath-cancel","/api/v1/oath-bindings","/api/v1/oath-feature-status","/api/v1/oath-feature-lock"};
		if(Product){ return restrictRoute(r,oathWithFeature,paths,8); }
		if(r.context && r.matches){
			const bool hasStatus=r.matches({true,{paths[6],std::strlen(paths[6])},{}});
			const bool hasLock=r.matches({true,{paths[7],std::strlen(paths[7])},{}});
			if(hasStatus!=hasLock){ return {}; }
			if(hasStatus){ return restrictRoute(r,oathWithFeature,paths,8); }
		}
		if(r.context && r.matches && r.matches({true,{paths[5],std::strlen(paths[5])},{}})){ return restrictRoute(r,oathWithBindings,paths,6); }
		return restrictRoute(r,oath,paths,5);
	}
	static bool passkeys(const ManagerHttpRequest& r){ return r.post && (r.path.equals("/api/v1/passkeys-cm-authenticate") || r.path.equals("/api/v1/passkeys-open") || r.path.equals("/api/v1/passkeys-read") || r.path.equals("/api/v1/passkeys-delete-prepare") || r.path.equals("/api/v1/passkeys-delete-auth-begin") || r.path.equals("/api/v1/passkeys-delete-commit") || r.path.equals("/api/v1/passkeys-delete-cancel")); }
	static ManagerHttpRoute passkeyRoute(ManagerHttpRoute r){ const char* paths[]={"/api/v1/passkeys-cm-authenticate","/api/v1/passkeys-open","/api/v1/passkeys-read","/api/v1/passkeys-delete-prepare","/api/v1/passkeys-delete-auth-begin","/api/v1/passkeys-delete-commit","/api/v1/passkeys-delete-cancel"}; return restrictRoute(r,passkeys,paths,7); }
	// 既存のUI型との互換性を維持し、明示選択されたページだけにパスキー経路を登録する。
	template<class U> static constexpr auto passkeysEnabled(int)->decltype(U::PasskeysEnabled){ return U::PasskeysEnabled; }
	template<class U> static constexpr bool passkeysEnabled(long){ return false; }
	static constexpr bool PasskeysEnabled=passkeysEnabled<Ui>(0);
	static bool inventory(const ManagerHttpRequest& r){ return r.post && (r.path.equals("/api/v1/inventory-read") || r.path.equals("/api/v1/inventory-metadata-edit")); }
	static ManagerHttpRoute inventoryRoute(ManagerHttpRoute r){ const char* paths[]={"/api/v1/inventory-read","/api/v1/inventory-metadata-edit"}; return restrictRoute(r,inventory,paths,2); }
	template<class U> static constexpr auto inventoryEnabled(int)->decltype(U::InventoryEnabled){ return U::InventoryEnabled; }
	template<class U> static constexpr bool inventoryEnabled(long){ return false; }
	static constexpr bool InventoryEnabled=inventoryEnabled<Ui>(0);
	static bool inventoryAction(const ManagerHttpRequest& r){
		return r.post && (r.path.equals("/api/v1/inventory-import-prepare") || r.path.equals("/api/v1/inventory-recheck-prepare") ||
			r.path.equals("/api/v1/inventory-action-auth-begin") || r.path.equals("/api/v1/inventory-action-cancel") ||
			r.path.equals("/api/v1/inventory-action-commit"));
	}
	static ManagerHttpRoute inventoryActionRoute(ManagerHttpRoute r){
		const char* paths[]={"/api/v1/inventory-import-prepare","/api/v1/inventory-recheck-prepare","/api/v1/inventory-action-auth-begin",
			"/api/v1/inventory-action-cancel","/api/v1/inventory-action-commit"};
		return restrictRoute(r,inventoryAction,paths,5);
	}
	template<class U> static constexpr auto inventoryActions(int)->decltype(U::InventoryActionsEnabled){ return U::InventoryActionsEnabled; }
	template<class U> static constexpr bool inventoryActions(long){ return false; }
	static constexpr bool InventoryActionsEnabled=inventoryActions<Ui>(0);
	// 復元は暗号化転送Portを明示接続した選択構成だけに限定する。
	static bool historyRestore(const ManagerHttpRequest& r){ return r.post && (r.path.equals("/api/v1/history-restore-prepare") || r.path.equals("/api/v1/history-restore-auth-begin") || r.path.equals("/api/v1/history-restore-commit") || r.path.equals("/api/v1/history-restore-status") || r.path.equals("/api/v1/history-restore-cancel")); }
	// 全履歴の作業領域と復号経路がある明示評価構成だけを対象にする。通常製品の公開範囲は変えない。
	template<class U> static constexpr auto wholeEnabled(int)->decltype(U::WholeHistoryRestoreEnabled){ return U::WholeHistoryRestoreEnabled; }
	template<class U> static constexpr bool wholeEnabled(long){ return false; }
	static bool historyWithWhole(const ManagerHttpRequest& r){ return historyRestore(r) || (r.post && r.path.equals("/api/v1/history-restore-whole")); }
	static ManagerHttpRoute historyRestoreRoute(ManagerHttpRoute r){
		const char* paths[]={"/api/v1/history-restore-prepare","/api/v1/history-restore-auth-begin","/api/v1/history-restore-commit","/api/v1/history-restore-status","/api/v1/history-restore-cancel","/api/v1/history-restore-whole"};
		return !Product && wholeEnabled<Ui>(0)?restrictRoute(r,historyWithWhole,paths,6):restrictRoute(r,historyRestore,paths,5);
	}
	template<class U> static constexpr auto historyRestoreEnabled(int)->decltype(U::HistoryRestoreEnabled){ return U::HistoryRestoreEnabled; }
	template<class U> static constexpr bool historyRestoreEnabled(long){ return false; }
	static constexpr bool HistoryRestoreEnabled=historyRestoreEnabled<Ui>(0);
	// 保護された物理承認方針は製品用の明示構成だけ。通常・Basic・RAM評価には登録しない。
	static bool presence(const ManagerHttpRequest& r){
		return r.post && (r.path.equals("/api/v1/fido-presence-read") || r.path.equals("/api/v1/fido-presence-prepare") ||
			r.path.equals("/api/v1/fido-presence-auth-begin") || r.path.equals("/api/v1/fido-presence-commit") || r.path.equals("/api/v1/fido-presence-cancel"));
	}
	static ManagerHttpRoute presenceRoute(ManagerHttpRoute r){
		const char* paths[]={"/api/v1/fido-presence-read","/api/v1/fido-presence-prepare","/api/v1/fido-presence-auth-begin","/api/v1/fido-presence-commit","/api/v1/fido-presence-cancel"};
		return restrictRoute(r,presence,paths,5);
	}
	template<class U> static constexpr auto presenceEnabled(int)->decltype(U::PresenceEnabled){ return U::PresenceEnabled; }
	template<class U> static constexpr bool presenceEnabled(long){ return false; }
	static constexpr bool PresenceEnabled=Product && presenceEnabled<Ui>(0);
	// 通常構成のRAMは増やさず、生成時だけ明示された評価用経路を追加する。
	template<class U> static constexpr auto changeEnabled(int)->decltype(U::OwnerChangeEnabled){ return U::OwnerChangeEnabled; }
	template<class U> static constexpr bool changeEnabled(long){ return false; }
	static constexpr bool ChangeEnabled=changeEnabled<Ui>(0);
	static constexpr std::size_t ChangeIndex=InventoryActionsEnabled?10:9;
	// 転送鍵は復元経路と信頼済み発行Portを明示したときだけ。通常構成はスロット自体を確保しない。
	template<class U> static constexpr auto grantsEnabled(int)->decltype(U::HistoryGrantEnabled){ return U::HistoryGrantEnabled; }
	template<class U> static constexpr bool grantsEnabled(long){ return false; }
	static constexpr bool Grants=grantsEnabled<Ui>(0);
	static constexpr std::size_t GrantIndex=ChangeIndex+(ChangeEnabled?1:0);
	static constexpr std::size_t RouteCount=GrantIndex+(Grants?1:0);
	static ManagerHttpRoute grantRoute(ManagerHttpRoute r){
		const char* paths[]={"/api/v1/history-restore-grant"};
		return restrictRoute(r,[](const ManagerHttpRequest& req){ return req.post && req.path.equals("/api/v1/history-restore-grant"); },paths,1);
	}
	bool grantReady(std::true_type){ return HistoryRestoreEnabled && routes_[GrantIndex].context && port_.historyGrantReady(); }
	bool grantReady(std::false_type){ return true; }
	ManagerHttpRoute routes_[RouteCount];
	ManagerHttpRouter<RouteCount> router_;
	// 製品Portは評価用の単なるSecureフラグとは別に、採用済み保護基盤の準備状態を供給する。
	// 所有者の一時的なロック状態とは別の判定で、鍵や保護ストア失効時には直ちに偽となること。
	bool oathProductReady(std::true_type){ return port_.oathProductReady(); }
	bool oathProductReady(std::false_type){ return true; }
	bool historyRestoreProductReady(std::true_type){ return port_.historyRestoreProductReady(); }
	bool historyRestoreProductReady(std::false_type){ return true; }
	bool passkeysProductReady(std::true_type){ return port_.passkeysProductReady(); }
	bool passkeysProductReady(std::false_type){ return true; }
	bool presenceProductReady(std::true_type){ return port_.presenceProductReady(); }
	bool presenceProductReady(std::false_type){ return true; }
	bool ready(){ return routes_[0].context && routes_[1].context && routes_[2].context && routes_[3].context && (!Ui::OathEnabled || routes_[4].context) && (!PasskeysEnabled || routes_[5].context) && (!InventoryEnabled || routes_[6].context) && (!InventoryActionsEnabled || (!Product && InventoryEnabled && PasskeysEnabled && routes_[ChangeIndex-1].context)) && (!ChangeEnabled || (!Product && routes_[ChangeIndex].context)) && (!HistoryRestoreEnabled || routes_[7].context) && (!PresenceEnabled || routes_[8].context) && access_.mode()==ManagerMode::Secure && port_.secureReady() && grantReady(std::integral_constant<bool,Grants>{}) && passkeysProductReady(std::integral_constant<bool,Product && PasskeysEnabled>{}) && oathProductReady(std::integral_constant<bool,Product && Ui::OathEnabled>{}) && historyRestoreProductReady(std::integral_constant<bool,Product && HistoryRestoreEnabled>{}) && presenceProductReady(std::integral_constant<bool,PresenceEnabled>{}); }
	bool allowed(const ManagerHttpPeer& p){ return p.connection && p.channel && p.usbManagement && p.transport==ManagerTransport::VerifiedHttps && access_.admit(ManagerOperation::OwnerAuthenticate,{p.transport,false,false,false,false,p.generation}) && ready(); }
public:
	static constexpr bool ProductPage=Product;
	ManagerHttpSecureOwnerPage(ManagerAccess& access,Port& port,ManagerHttpRoute enroll,ManagerHttpRoute auth,ManagerHttpRoute unlock,ManagerHttpRoute recover,ManagerHttpRoute oath={},ManagerHttpRoute passkey={},ManagerHttpRoute records={},ManagerHttpRoute restore={},ManagerHttpRoute policy={},ManagerHttpRoute actions={},ManagerHttpRoute change={},ManagerHttpRoute grant={}):access_(access),port_(port),routes_{enrollRoute(enroll),authRoute(auth),vaultRoute(unlock),recoveryRoute(recover),Ui::OathEnabled?oathRoute(oath):ManagerHttpRoute{},PasskeysEnabled?passkeyRoute(passkey):ManagerHttpRoute{},InventoryEnabled?inventoryRoute(records):ManagerHttpRoute{},HistoryRestoreEnabled?historyRestoreRoute(restore):ManagerHttpRoute{},PresenceEnabled?presenceRoute(policy):ManagerHttpRoute{}},router_(access,routes_){
		if(InventoryActionsEnabled && !Product){ routes_[ChangeIndex-1]=inventoryActionRoute(actions); }
		if(ChangeEnabled && !Product){ routes_[ChangeIndex]=changeRoute(change); }
		if(Grants && HistoryRestoreEnabled){ routes_[GrantIndex]=grantRoute(grant); }
	}
	ManagerHttpSecureOwnerPage(const ManagerHttpSecureOwnerPage&)=delete;
	ManagerHttpSecureOwnerPage& operator=(const ManagerHttpSecureOwnerPage&)=delete;
	std::uint32_t clock(){ return port_.clock(); }
	bool random(std::uint8_t* out,std::size_t size){ return ready() && port_.random(out,size) && ready(); }
	bool render(const ManagerHttpRequest& r,const ManagerHttpPeer& p,const char* csrf,char* out,std::size_t cap,std::size_t& n,ManagerHttpView* tail=nullptr){
		n=0; if(tail){ *tail={}; }
		if(!allowed(p) || !router_.beginUi(p)){ return false; }
		if(Ui::render(r,access_,p.transport,p.usbManagement,p.channel,p.generation,csrf,out,cap,n,tail)==ManagerUiResult::Ok){ return true; }
		router_.responseComplete(p.connection,false,clock()); return false;
	}
	ManagerHttpStatus api(const ManagerHttpRequest& r,const ManagerHttpPeer& p,std::uint32_t now,std::uint8_t* out,std::size_t cap,std::size_t& n){ n=0; if(!allowed(p)){ return ManagerHttpStatus::Denied; } return router_.dispatch(r,p,now,out,cap,n); }
	bool permit(const ManagerHttpPeer& p){ if(!allowed(p)){ router_.revokeResponse(p); return false; } return router_.permit(p,clock()); }
	// 後続Flash処理にも同じ製品準備状態を要求する。一要求の応答寿命とは分離する。
	bool permitsDeferredHistoryRestore(const ManagerHttpPeer& p){ return Product && HistoryRestoreEnabled && allowed(p); }
	void responseComplete(std::uint64_t id,bool ok){ router_.responseComplete(id,ok && ready(),clock()); }
	void channelClosed(std::uint64_t id){ router_.channelClosed(id,clock()); }
};
// 明示選択された製品構成だけで使用する。個々の操作の再認証・物理承認や実保存Portの代用ではない。
template<class Port,class Ui> using ManagerHttpProductOwnerPage=ManagerHttpSecureOwnerPage<Port,Ui,true>;
}

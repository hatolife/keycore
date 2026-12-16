#pragma once
#include <keycore/manager_write_coordinator.hpp>
#include <keycore/manager_http_peer.hpp>
#include <cstddef>
#include <cstring>
namespace keycore {
enum class ManagerPasskeyResult : std::uint8_t { Ok, Denied, Busy, Invalid, Conflict, Unavailable, Unknown, Unsupported };
using ManagerPasskeyPeer=ManagerHttpPeer;
// 保存領域の単調世代は内部専用。標準CTAPを含む全変更で更新する。
struct ManagerPasskeyInfo {
	std::uint64_t revision=0;
	std::uint32_t existing=0,remaining=0;
	bool operator==(const ManagerPasskeyInfo& b) const{ return revision==b.revision && existing==b.existing && remaining==b.remaining; }
};
struct ManagerPasskeyText {
	std::uint16_t size=0;
	char data[256]{};
	bool valid() const{
		if(size>sizeof(data)){ return false; }
		for(std::size_t i=0;i<size;){
			const auto c=static_cast<unsigned char>(data[i++]);
			if(c<32 || c==127){ return false; }
			if(c<128){ continue; }
			unsigned n=0; std::uint32_t cp=0,min=0;
			if(c>=0xc2 && c<=0xdf){ n=1; cp=c&31; min=0x80; }
			else if(c>=0xe0 && c<=0xef){ n=2; cp=c&15; min=0x800; }
			else if(c>=0xf0 && c<=0xf4){ n=3; cp=c&7; min=0x10000; }
			else{ return false; }
			if(n>size-i){ return false; }
			while(n--){ const auto b=static_cast<unsigned char>(data[i++]); if((b&0xc0)!=0x80){ return false; } cp=(cp<<6)|(b&63); }
			if(cp<min || cp>0x10ffff || (cp>=0xd800 && cp<=0xdfff)){ return false; }
		}
		return true;
	}
	bool operator==(const ManagerPasskeyText& b) const{ return size<=sizeof(data) && size==b.size && std::memcmp(data,b.data,size)==0; }
};
struct ManagerPasskeyDisplay {
	ManagerPasskeyText rp,service,account,name;
	bool valid() const{ return rp.size && rp.size<=253 && rp.valid() && service.valid() && account.valid() && name.valid(); }
	bool operator==(const ManagerPasskeyDisplay& b) const{ return rp==b.rp && service==b.service && account==b.account && name==b.name; }
};
// 内部照合用の指紋。credential ID・user handle・公開鍵・秘密鍵はサービスへ渡さない。
struct ManagerPasskeyRecord {
	ManagerPasskeyDisplay display;
	std::uint8_t identity[32]{};
	bool valid() const{ unsigned bits=0; for(auto b:identity){ bits|=b; } return bits && display.valid(); }
	bool operator==(const ManagerPasskeyRecord& b) const{ return display==b.display && std::memcmp(identity,b.identity,sizeof(identity))==0; }
};
struct ManagerPasskeyCatalog { std::uint64_t view=0; std::uint32_t existing=0,remaining=0; };
// Backendは信頼済み内部層。info/read/contains/eraseの全操作で対象セッションのcm権限を強制する。
// info(session,info), read(session,index,record), contains(session,identity,found), erase(session,revision,index,identity,permit) はboolを返す。
// eraseは同一世代・同一指紋の単一discoverable credentialのみを原子的に削除する。指紋はcredential ID/RP/user handle等を一意に拘束する。
// now(fallback)は長時間処理後の信頼済み単調時計を返し、eraseは不可逆処理の直前にもpermitを検査する。
// 全ストレージアクセスは同じCoordinatorの排他下で同期実行し、途中で他の処理を実行しない。未接続のBackendでは機能を有効化しない。
template<class Backend> class ManagerPasskeys {
	using R=ManagerPasskeyResult;
	ManagerAccess& access_;
	ManagerOwnerSession& owner_;
	ManagerWriteCoordinator& coordinator_;
	Backend& backend_;
	std::uint64_t serial_=0,view_=0,channel_=0,fidoGeneration_=0;
	std::uint32_t generation_=0,session_=0,opened_=0,index_=0;
	ManagerPasskeyInfo info_{};
	ManagerPasskeyRecord selected_{};
	bool selectedValid_=false;
	ManagerWriteTarget pending_{};
	static void wipe(ManagerPasskeyRecord& r){ auto* p=reinterpret_cast<volatile unsigned char*>(&r); for(std::size_t i=0;i<sizeof(r);++i){ p[i]=0; } }
	void clearSelection(){ wipe(selected_); selectedValid_=false; index_=0; }
	void clear(){ if(pending_.target){ owner_.cancelReauth(pending_.channel,ManagerOperation::DeletePasskey,pending_.target); coordinator_.cancelReservation(pending_); } pending_={}; view_=channel_=fidoGeneration_=0; generation_=session_=opened_=0; info_={}; clearSelection(); }
	bool peer(const ManagerPasskeyPeer& p,std::uint32_t now){
		if(!owner_.usesAccess(access_) || !coordinator_.usesOwner(access_,owner_) || !p.usbManagement || !p.channel || p.transport!=ManagerTransport::VerifiedHttps || p.generation!=access_.generation()){ return false; }
		return owner_.admit(p.channel,ManagerOperation::ReadPasskeys,0,false,now);
	}
	bool same(const ManagerPasskeyPeer& p) const{ return view_ && p.channel==channel_ && p.generation==generation_; }
	static bool valid(const ManagerPasskeyInfo& i){ return i.revision && i.existing<=1024; }
public:
	ManagerPasskeys(ManagerAccess& access,ManagerOwnerSession& owner,ManagerWriteCoordinator& coordinator,Backend& backend):access_(access),owner_(owner),coordinator_(coordinator),backend_(backend){}
	ManagerPasskeys(const ManagerPasskeys&)=delete;
	ManagerPasskeys& operator=(const ManagerPasskeys&)=delete;
	~ManagerPasskeys(){ clear(); }
	std::uint64_t currentFidoGeneration() const{ return coordinator_.fidoGeneration(); }
	std::uint32_t currentTime(std::uint32_t fallback){ return backend_.now(fallback); }
	void poll(std::uint32_t now){
		if(view_ && (fidoGeneration_!=coordinator_.fidoGeneration() || generation_!=access_.generation() || owner_.sessionId(channel_,now)!=session_ || now-opened_>=60000u || (pending_.target && !coordinator_.reservationValid(pending_,now)))){ clear(); }
	}
	void channelClosed(std::uint64_t channel){ if(channel && channel==channel_){ clear(); } coordinator_.channelClosed(channel); }
	void invalidate(){ clear(); }
	// 配送時にも一覧・削除予約・再認証試行が同じ内部状態に属することを確認する。
	bool viewResponseValid(const ManagerPasskeyPeer& p,std::uint64_t view,std::uint32_t now){ poll(now); return same(p) && view==view_; }
	bool deletionResponseValid(const ManagerPasskeyPeer& p,std::uint64_t target,std::uint32_t attempt,std::uint32_t now){
		poll(now); return same(p) && target && target==pending_.target && (!attempt || owner_.pendingReauth(p.channel,attempt,ManagerOperation::DeletePasskey,target,now));
	}
	R open(const ManagerPasskeyPeer& p,std::uint32_t now,ManagerPasskeyCatalog& out){
		out={}; poll(now);
		if(!peer(p,now)){ return R::Denied; }
		if(pending_.target){ return R::Busy; }
		clear();
		if(serial_==UINT64_MAX || !coordinator_.fidoGeneration()){ return R::Unavailable; }
		const auto session=owner_.sessionId(p.channel,now);
		const auto lock=coordinator_.beginRead(now); if(!lock){ return R::Busy; }
		ManagerPasskeyInfo current{};
		const bool ok=backend_.info(session,current);
		coordinator_.finishRead(lock); now=currentTime(now);
		if(!ok || !valid(current)){ return R::Unavailable; }
		if(!session || owner_.sessionId(p.channel,now)!=session || p.generation!=access_.generation()){ return R::Denied; }
		view_=++serial_; fidoGeneration_=coordinator_.fidoGeneration(); channel_=p.channel; generation_=p.generation; session_=session; opened_=now; info_=current;
		out={view_,info_.existing,info_.remaining}; return R::Ok;
	}
	R read(const ManagerPasskeyPeer& p,std::uint64_t view,std::uint32_t index,std::uint32_t now,ManagerPasskeyDisplay& out){
		out={}; poll(now);
		if(!peer(p,now) || !same(p) || view!=view_){ return R::Denied; }
		if(pending_.target){ return R::Busy; }
		clearSelection();
		if(index>=info_.existing){ return R::Invalid; }
		const auto lock=coordinator_.beginRead(now); if(!lock){ return R::Busy; }
		ManagerPasskeyInfo before{},after{};
		const bool ok=backend_.info(session_,before) && before==info_ && backend_.read(session_,index,selected_) && selected_.valid() && backend_.info(session_,after) && after==before;
		coordinator_.finishRead(lock); now=currentTime(now);
		if(!ok){ clear(); return R::Conflict; }
		if(owner_.sessionId(p.channel,now)!=session_ || p.generation!=access_.generation() || now-opened_>=60000u){ clear(); return R::Denied; }
		index_=index; selectedValid_=true; out=selected_.display; return R::Ok;
	}
	// 0032等の信頼済み内部処理専用。表示済みの同一行だけを共有読取り排他下で借用する。
	// visitは同期の読取り/候補生成だけを行う。別の排他を取得せず、失敗時の候補や識別子を保持しない。
	template<class Visit> R inspectSelected(const ManagerPasskeyPeer& p,std::uint64_t view,std::uint32_t index,std::uint32_t now,Visit visit,ManagerPasskeyInfo* catalog=nullptr){
		if(catalog){ *catalog={}; }
		poll(now);
		if(!peer(p,now) || !same(p) || view!=view_){ return R::Denied; }
		if(pending_.target){ return R::Busy; }
		if(!selectedValid_ || index!=index_){ return R::Invalid; }
		const auto lock=coordinator_.beginRead(now); if(!lock){ return R::Busy; }
		const bool ok=backend_.withVerifiedRecord(session_,info_,index,selected_,visit);
		const bool finished=coordinator_.finishRead(lock); now=currentTime(now); poll(now);
		if(!ok || !finished || !same(p) || view!=view_){ clear(); return R::Conflict; }
		if(catalog){ *catalog=info_; }
		return R::Ok;
	}
	// 削除対象は直前に表示した1件に限る。対象を選択した後で別のレコードに差し替えない。
	R prepare(const ManagerPasskeyPeer& p,std::uint64_t view,std::uint32_t index,bool confirmed,std::uint32_t now,std::uint64_t& target){
		target=0; poll(now);
		if(!peer(p,now) || !same(p) || view!=view_){ return R::Denied; }
		if(pending_.target){ return R::Busy; }
		if(!confirmed || !selectedValid_ || index!=index_){ clearSelection(); return R::Invalid; }
		if(!coordinator_.reserveNew(ManagerWriteKind::DeletePasskey,p.channel,p.transport,now,pending_)){ return R::Busy; }
		target=pending_.target; return R::Ok;
	}
	std::uint32_t beginReauth(const ManagerPasskeyPeer& p,std::uint64_t target,std::uint32_t now){
		poll(now); if(!peer(p,now) || !same(p) || !target || target!=pending_.target){ return 0; }
		return coordinator_.beginReauth(pending_,now);
	}
	R cancel(const ManagerPasskeyPeer& p,std::uint64_t target,std::uint32_t now){
		poll(now); if(!peer(p,now) || !same(p) || !target || target!=pending_.target){ return R::Denied; }
		clear(); return R::Ok;
	}
	R commit(const ManagerPasskeyPeer& p,std::uint64_t target,std::uint32_t now){
		poll(now);
		if(!peer(p,now) || !same(p) || !target || target!=pending_.target){ return R::Denied; }
		const auto lock=coordinator_.beginWrite(pending_,p.transport,now); owner_.cancelReauth(p.channel,ManagerOperation::DeletePasskey,pending_.target); pending_={};
		if(!lock){ clear(); return R::Denied; }
		ManagerPasskeyInfo before{},after{}; ManagerPasskeyRecord current{};
		R result=R::Conflict;
		if(backend_.info(session_,before) && before==info_ && backend_.read(session_,index_,current) && current.valid() && current==selected_ && coordinator_.canContinue(lock,currentTime(now))){
			// 削除呼出し後は失敗も結果不明として扱い、同じ予約で再実行しない。
			result=R::Unknown;
			bool found=true;
			if(backend_.erase(session_,before.revision,index_,selected_.identity,[&](){ return coordinator_.canContinue(lock,currentTime(now)); }) && backend_.info(session_,after) && valid(after) && after.revision>before.revision && before.existing && after.existing==before.existing-1 && backend_.contains(session_,selected_.identity,found) && !found && coordinator_.canContinue(lock,currentTime(now))){ result=R::Ok; }
		}
		wipe(current); coordinator_.finishWrite(lock); clear(); return result;
	}
};
}

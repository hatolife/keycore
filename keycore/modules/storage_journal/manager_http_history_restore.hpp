#pragma once
#include <manager_history_backup_restore.hpp>
#include <keycore/manager_http_router.hpp>
#include <algorithm>
namespace keycore {
// 信頼済み通信層と所有者セッションから構築する復元対象。単一TCP接続番号には拘束しない。
struct ManagerHistoryRestoreContext {
	std::uint64_t device=0,channel=0;
	std::uint32_t generation=0,session=0,revision=0,destination=0;
	bool valid() const{ return device && channel && generation && session && revision; }
	bool operator==(const ManagerHistoryRestoreContext& o) const{ return device==o.device && channel==o.channel && generation==o.generation && session==o.session && revision==o.revision && destination==o.destination; }
};
// 選択式の単一履歴復元境界。Portは個体信頼・事前バックアップを検査し、認証暗号の完全性検証後だけKCE v1/v2を借用させる。
// Portは同じ復元対象に対する事前バックアップ確認と認証暗号の検証を行う。確認は再評価可能で副作用を持たない。
// 平文HTTP復元経路を持たない。Portの復号器が成立しない構成ではルートを登録しない。
template<class Store,class Port,std::size_t MaxCipher=8192> class ManagerHttpHistoryRestore {
	using S=ManagerHttpStatus;
	using R=typename Store::Result;
	using I=HistoryImportStatus;
	using Restore=ManagerHistoryBackupRestore<Store>;
	Restore& restore_; ManagerAccess& access_; ManagerOwnerSession& owner_; Port& port_;
	ManagerHttpPeer peer_{},response_{};
	ManagerHistoryRestoreContext context_{};
	std::uint32_t started_=0,attempt_=0;
	std::uint64_t target_=0;
	R result_=R::Idle;
	enum class Reply { None, Prepare, Auth, Commit, Status, Cancel };
	Reply reply_=Reply::None;
	bool delivered_=false;
	static_assert(MaxCipher && MaxCipher<=ManagerHttpResponse::MaxBody-8,"invalid encrypted restore limit");
	static std::uint64_t read(const char* p,unsigned n){ std::uint64_t v=0; for(unsigned i=0;i<n;++i){ v|=std::uint64_t(static_cast<unsigned char>(p[i]))<<(8*i); } return v; }
	static void write(std::uint8_t* p,std::uint64_t v,unsigned n){ for(unsigned i=0;i<n;++i){ p[i]=static_cast<std::uint8_t>(v>>(8*i)); } }
	static std::uint8_t wire(R r){
		switch(r){ case R::Idle: return 0; case R::Pending: return 1; case R::Saved: return 2; case R::Unchanged: return 3; case R::Denied: return 4; case R::Busy: return 5; case R::Invalid: return 6; case R::StorageError: return 7; case R::Aborted: return 8; case R::Conflict: return 9; case R::CommitUncertain: return 10; }
		return 10;
	}
	bool allowed(const ManagerHttpPeer& p,std::uint32_t now){ return p.connection && p.channel && p.usbManagement && p.transport==ManagerTransport::VerifiedHttps && access_.mode()==ManagerMode::Secure && p.generation==access_.generation() && owner_.sessionId(p.channel,now); }
	bool same(const ManagerHttpPeer& p,std::uint32_t now){ return target_ && allowed(p,now) && peer_.channel==p.channel && peer_.generation==p.generation && owner_.sessionId(p.channel,now)==context_.session; }
	bool guard(){ return same(peer_,port_.clock()) && port_.restoreAllowed(context_); }
	void clearReply(){ response_={}; reply_=Reply::None; attempt_=0; }
	void abort(){ restore_.cancel(); result_=R::Aborted; delivered_=false; }
	void clear(){ abort(); peer_={}; context_={}; started_=0; target_=0; result_=R::Idle; clearReply(); }
	void reply(const ManagerHttpPeer& p,Reply r){ response_=p; reply_=r; }
	// KCRP v1の差分は現在の改訂、容量、上限、各ID・属性・名称のみ。生の設定画像は含めない。
	static bool preview(const typename Restore::Preview& v,std::uint64_t id,std::uint8_t* out,std::size_t cap,std::size_t& n){
		if(!v.revision || !id || v.beforeCount>10 || v.afterCount>10 || v.beforeBytes>UINT32_MAX || v.afterBytes>UINT32_MAX || v.beforeLimits.history>10 || v.beforeLimits.profiles>10 || v.afterLimits.history>10 || v.afterLimits.profiles>10){ return false; }
		const auto size=32+40*(v.beforeCount+v.afterCount); if(!out || cap<size){ return false; }
		std::fill_n(out,size,0); out[0]='K'; out[1]='C'; out[2]='R'; out[3]='P'; out[4]=1;
		out[5]=static_cast<std::uint8_t>(v.beforeCount); out[6]=static_cast<std::uint8_t>(v.afterCount); write(out+8,id,8); write(out+16,v.revision,4); write(out+20,v.beforeBytes,4); write(out+24,v.afterBytes,4);
		out[28]=static_cast<std::uint8_t>(v.beforeLimits.history); out[29]=static_cast<std::uint8_t>(v.beforeLimits.profiles); out[30]=static_cast<std::uint8_t>(v.afterLimits.history); out[31]=static_cast<std::uint8_t>(v.afterLimits.profiles);
		std::size_t offset=32;
		auto rows=[&](const auto& entries,std::size_t count){ for(std::size_t i=0;i<count;++i){ const auto& e=entries[i]; if(!e.info.id || e.nameLength>e.name.size()){ return false; } write(out+offset,e.info.id,4); out[offset+4]=(e.info.kind==HistoryEntryKind::Profile?1:0)|(e.info.active?2:0)|(e.info.protectedEntry?4:0)|(e.info.recoveryRequired?8:0); out[offset+5]=e.nameLength; std::copy_n(e.name.begin(),e.nameLength,out+offset+8); offset+=40; } return true; };
		if(!rows(v.before,v.beforeCount) || !rows(v.after,v.afterCount)){ std::fill_n(out,size,0); return false; }
		n=size; return true;
	}
public:
	ManagerHttpHistoryRestore(Restore& restore,ManagerAccess& access,ManagerOwnerSession& owner,Port& port):restore_(restore),access_(access),owner_(owner),port_(port){}
	ManagerHttpHistoryRestore(const ManagerHttpHistoryRestore&)=delete;
	ManagerHttpHistoryRestore& operator=(const ManagerHttpHistoryRestore&)=delete;
	static bool matches(const ManagerHttpRequest& r){ return r.post && (r.path.equals("/api/v1/history-restore-prepare") || r.path.equals("/api/v1/history-restore-auth-begin") || r.path.equals("/api/v1/history-restore-commit") || r.path.equals("/api/v1/history-restore-status") || r.path.equals("/api/v1/history-restore-cancel")); }
	void poll(std::uint32_t now){
		if(!target_){ return; }
		if(!same(peer_,now)){ clear(); return; }
		restore_.poll(now);
		if(result_==R::Pending && (now-started_>=30000u || !restore_.pending() || !guard())){ abort(); }
	}
	S dispatch(const ManagerHttpRequest& r,const ManagerHttpPeer& p,std::uint32_t,std::uint8_t* out,std::size_t cap,std::size_t& n){
		n=0; const auto now=port_.clock(); poll(now);
		if(!matches(r)){ return S::NotFound; }
		if(!allowed(p,now)){ return S::Denied; }
		if(response_.connection){ return S::Busy; }
		if(!r.body.data){ return S::Invalid; }
		if(r.path.equals("/api/v1/history-restore-prepare")){
			if(restore_.pending()){ return S::Busy; }
			if(r.body.size<=8 || r.body.size>MaxCipher+8 || !out || cap<832){ return S::Invalid; }
			const auto revision=static_cast<std::uint32_t>(read(r.body.data,4)),destination=static_cast<std::uint32_t>(read(r.body.data+4,4));
			const ManagerHistoryRestoreContext context{restore_.deviceId(),p.channel,p.generation,owner_.sessionId(p.channel,now),revision,destination};
			if(!context.valid() || !(static_cast<unsigned char>(r.body.data[8])&0x80) || !port_.restoreAllowed(context)){ return S::Denied; }
			clear(); peer_=p; context_=context; started_=now;
			// 復号器は完全性検証を済ませた画像だけを一度借用させ、借用終了時に秘密を消去する。
			typename Restore::Preview view{}; std::uint64_t id=0; I status=I::Invalid; bool visited=false,duplicate=false;
			auto clock=[&](){ return port_.clock(); };
			auto permit=[&](){ return allowed(p,clock()) && owner_.sessionId(p.channel,clock())==context_.session && clock()-started_<30000u && port_.restoreAllowed(context_); };
			const bool decoded=port_.decryptSingle(context_,reinterpret_cast<const std::uint8_t*>(r.body.data+8),r.body.size-8,[&](const auto& entry){
				if(visited){ duplicate=true; return false; } visited=true;
				if(!permit()){ return false; }
				status=restore_.prepareSingle(p,revision,entry,destination,view,id,clock,permit); return status==I::Ready;
			});
			if(!decoded || !visited || duplicate || status!=I::Ready || !id || !permit() || !preview(view,id,out,cap,n)){ clear(); return S::Denied; }
			target_=id; result_=R::Pending; reply(p,Reply::Prepare); return S::Ok;
		}
		if(r.body.size!=8){ return S::Invalid; }
		const auto id=read(r.body.data,8); if(!id || id!=target_ || !same(p,now)){ return S::Denied; }
		if(r.path.equals("/api/v1/history-restore-status")){ if(!out || cap<1){ return S::Invalid; } out[0]=wire(result_); n=1; reply(p,Reply::Status); return S::Ok; }
		if(result_!=R::Pending || restore_.writing()){ return S::Conflict; }
		if(r.path.equals("/api/v1/history-restore-cancel")){ abort(); reply(p,Reply::Cancel); return S::Ok; }
		if(r.path.equals("/api/v1/history-restore-auth-begin")){
			if(!out || cap<4){ return S::Invalid; }
			attempt_=restore_.beginReauth(p,id,now); if(!attempt_){ return S::Denied; }
			write(out,attempt_,4); n=4; reply(p,Reply::Auth); return S::Ok;
		}
		if(!out || cap<1){ return S::Invalid; }
		result_=restore_.confirm(p,id,true,[&](){ return port_.clock(); },[&](){ return guard(); });
		out[0]=wire(result_); n=1; reply(p,Reply::Commit); return S::Ok;
	}
	bool permit(const ManagerHttpPeer& p,std::uint32_t now){
		poll(now); if(!same(p,now) || !p.connection || p.connection!=response_.connection){ return false; }
		if(reply_==Reply::Prepare){ return result_==R::Pending && restore_.pending() && !restore_.writing(); }
		if(reply_==Reply::Auth){ return result_==R::Pending && owner_.pendingReauth(p.channel,attempt_,ManagerOperation::ImportBackup,target_,now); }
		if(reply_==Reply::Commit && result_==R::Pending){ return restore_.writing() && !delivered_; }
		return reply_==Reply::Commit || reply_==Reply::Status || reply_==Reply::Cancel;
	}
	void responseComplete(std::uint64_t connection,bool ok,std::uint32_t now){
		if(!connection || connection!=response_.connection){ return; }
		ok=ok && permit(response_,now); const auto r=reply_; clearReply();
		if(!ok && result_==R::Pending && (r==Reply::Prepare || r==Reply::Auth || r==Reply::Commit)){ abort(); }
		else if(ok && r==Reply::Commit && result_==R::Pending && restore_.writing()){ delivered_=true; }
	}
	void channelClosed(std::uint64_t channel){ if(channel && channel==peer_.channel){ clear(); } restore_.channelClosed(channel); }
	// Flash操作は確定応答の配送完了後、外側タスクの新しい許可がある場合だけ進行する。
	template<class Guard> void advance(Guard writePermitted){ poll(port_.clock()); if(result_!=R::Pending || !restore_.writing() || !delivered_){ return; } result_=restore_.advance([&](){ return port_.clock(); },[&](){ return guard() && writePermitted(); }); }
	ManagerHttpRoute route(){
		return {this,matches,
			[](void* p,const ManagerHttpRequest& r,const ManagerHttpPeer& peer,std::uint32_t now,std::uint8_t* out,std::size_t cap,std::size_t& n){ return static_cast<ManagerHttpHistoryRestore*>(p)->dispatch(r,peer,now,out,cap,n); },
			[](void* p,const ManagerHttpPeer& peer,std::uint32_t now){ return static_cast<ManagerHttpHistoryRestore*>(p)->permit(peer,now); },
			[](void* p,std::uint64_t id,bool delivered,std::uint32_t now){ static_cast<ManagerHttpHistoryRestore*>(p)->responseComplete(id,delivered,now); },
			[](void* p,std::uint64_t channel){ static_cast<ManagerHttpHistoryRestore*>(p)->channelClosed(channel); }};
	}
};
}

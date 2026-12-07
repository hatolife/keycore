#pragma once
#include <keycore/manager_http.hpp>
#include <keycore/manager_http_response.hpp>
#include <manager_history_write.hpp>
namespace keycore {
// 検証済み論理チャネル専用。HTTP受信処理と外側タスクによる保存進行を分離する。
// 物理承認・再認証の成功は共有Coordinator/OwnerSessionだけから供給する。
template<class Store> class ManagerHttpHistory {
	using S=ManagerHttpStatus;
	using R=StagedStoreResult;
	ManagerHistoryWrite<Store>& writer_;
	ManagerAccess& access_;
	ManagerOwnerSession& owner_;
	ManagerHttpPeer peer_{};
	std::uint32_t session_=0,started_=0;
	std::uint64_t target_=0,reservationConnection_=0,commitConnection_=0;
	R result_=R::Idle;
	bool delivered_=false;
	bool allowed(const ManagerHttpPeer& p,std::uint32_t now){
		if(!p.usbManagement || !p.channel || !access_.admit(ManagerOperation::ReadKeymap,{p.transport,false,false,false,false,p.generation})){ return false; }
		if(access_.mode()==ManagerMode::Basic){ return p.transport==ManagerTransport::Http; }
		return access_.mode()==ManagerMode::Secure && p.transport==ManagerTransport::VerifiedHttps && owner_.sessionId(p.channel,now);
	}
	bool same(const ManagerHttpPeer& p,std::uint64_t target,std::uint32_t now){ return target && target==target_ && peer_.channel==p.channel && peer_.generation==p.generation && peer_.transport==p.transport && allowed(p,now) && (access_.mode()==ManagerMode::Basic || owner_.sessionId(p.channel,now)==session_); }
	void clear(){ peer_={}; session_=started_=0; target_=reservationConnection_=commitConnection_=0; result_=R::Idle; delivered_=false; }
	static std::uint64_t readId(const char* p){ std::uint64_t v=0; for(unsigned i=0;i<8;++i){ v|=std::uint64_t(static_cast<unsigned char>(p[i]))<<(8*i); } return v; }
	static void writeId(std::uint8_t* p,std::uint64_t v){ for(unsigned i=0;i<8;++i){ p[i]=static_cast<std::uint8_t>(v>>(8*i)); } }
	// HTTP履歴操作の結果には固定値を用い、内部enumの並び順を通信仕様にしない。
	static std::uint8_t wire(R r){
		switch(r){
		case R::Idle: return 0;
		case R::Pending: return 1;
		case R::Saved: return 2;
		case R::Unchanged: return 3;
		case R::Denied: return 4;
		case R::Busy: return 5;
		case R::Invalid: return 6;
		case R::StorageError: return 7;
		case R::Aborted: return 8;
		case R::Conflict: return 9;
		case R::CommitUncertain: return 10;
		}
		return 10;
	}
public:
	ManagerHttpHistory(ManagerHistoryWrite<Store>& writer,ManagerAccess& access,ManagerOwnerSession& owner):writer_(writer),access_(access),owner_(owner){}
	ManagerHttpHistory(const ManagerHttpHistory&)=delete;
	ManagerHttpHistory& operator=(const ManagerHttpHistory&)=delete;
	static bool matches(const ManagerHttpRequest& req){ return req.post && (req.path.equals("/api/v1/history-prepare") || req.path.equals("/api/v1/history-save-prepare") || req.path.equals("/api/v1/history-save-prepare-edit") || req.path.equals("/api/v1/history-auth-begin") || req.path.equals("/api/v1/history-commit") || req.path.equals("/api/v1/history-cancel") || req.path.equals("/api/v1/history-status")); }
	void poll(std::uint32_t now){
		if(!target_){ return; }
		if(!same(peer_,target_,now)){ writer_.cancel(); clear(); return; }
		if(result_==R::Pending && now-started_>=30000u){ writer_.cancel(); result_=R::Aborted; }
		writer_.poll(now);
		if(result_==R::Pending && !writer_.pending()){ result_=R::Aborted; }
	}
	void channelClosed(std::uint64_t channel){ if(channel && peer_.channel==channel){ writer_.cancel(); clear(); } writer_.channelClosed(channel); }
	// prepareはWebHIDと同じ48Bの編集/容量変更形式。応答の8Bはサーバー発行の対象番号。
	template<class Clock,class Guard> S dispatch(const ManagerHttpRequest& req,const ManagerHttpPeer& peer,Clock clock,Guard guard,std::uint8_t* out,std::size_t capacity,std::size_t& written){
		written=0; const auto now=clock(); poll(now);
		if(!matches(req)){ return S::NotFound; }
		if(!allowed(peer,now)){ return S::Denied; }
		const bool compare=req.path.equals("/api/v1/history-save-prepare-edit");
		const bool save=compare || req.path.equals("/api/v1/history-save-prepare");
		if((!save || compare) && !req.body.data){ return S::Invalid; }
		if(save || req.path.equals("/api/v1/history-prepare")){
			if(writer_.pending()){ return S::Busy; }
			if(!out || capacity<8 || (save && !compare && req.body.size) || (compare && req.body.size!=std::tuple_size<typename Store::SaveImage>::value) || (!save && req.body.size!=48)){ return S::Invalid; }
			std::uint64_t target=0;
			if(save){
				if(!peer.connection || !writer_.prepareSave(peer,target,clock,guard,compare?reinterpret_cast<const std::uint8_t*>(req.body.data):nullptr,compare?req.body.size:0) || !target){ return S::Denied; }
			}else{
				const auto* p=reinterpret_cast<const std::uint8_t*>(req.body.data); const auto revision=imageRead32(p); const auto kind=p[4];
				if(!revision || kind>8){ return S::Invalid; }
				if(kind==7 || kind==8){
					for(std::size_t i=5;i<48;++i){ if(p[i]){ return S::Invalid; } }
					HistoryEditRequest edit{}; edit.kind=static_cast<HistoryEditKind>(kind); HistoryEditStatus status;
					if(!writer_.prepareEdit(peer,revision,edit,status,target,clock,guard)){ return S::Denied; }
					if(!target){ return S::Conflict; }
				}else if(kind==6){
					std::array<std::uint32_t,10> selected{}; const auto count=p[7];
					if(!p[6] || unsigned(p[5])+p[6]>10 || count>selected.size()){ return S::Invalid; }
					for(std::size_t i=0;i<selected.size();++i){ selected[i]=imageRead32(p+8+i*4); if((i<count)!=bool(selected[i])){ return S::Invalid; } }
					typename ManagerHistoryWrite<Store>::View view{};
					if(!writer_.prepareResize(peer,revision,{p[5],p[6]},selected.data(),count,view,target,clock,guard)){ return S::Denied; }
					if(!target){ return S::Conflict; }
				}else{
					HistoryEditRequest edit; edit.kind=static_cast<HistoryEditKind>(kind); edit.nameLength=p[5]; edit.protection=p[6]!=0; edit.id=imageRead32(p+8); edit.evict=imageRead32(p+12); std::copy_n(p+16,32,edit.name.begin());
					if(p[6]>1 || p[7] || !edit.id || !history_edit_detail::validName(edit) || (kind!=0 && kind!=2 && edit.nameLength) || (kind!=1 && edit.protection) || (kind!=4 && edit.evict)){ return S::Invalid; }
					HistoryEditStatus status;
					if(!writer_.prepareEdit(peer,revision,edit,status,target,clock,guard)){ return S::Denied; }
					if(!target){ return S::Conflict; }
				}
			}
			clear(); peer_=peer; session_=owner_.sessionId(peer.channel,clock()); target_=target; started_=now; result_=R::Pending;
			if(!same(peer,target,clock())){ writer_.cancel(); clear(); return S::Denied; }
			reservationConnection_=peer.connection; writeId(out,target); written=8; return S::Ok;
		}
		if(req.body.size!=8){ return S::Invalid; }
		const auto id=readId(req.body.data);
		if(!same(peer,id,now)){ return S::Denied; }
		if(req.path.equals("/api/v1/history-status")){
			if(!out || capacity<1){ return S::Invalid; }
			out[0]=wire(result_); written=1; return S::Ok;
		}
		if(result_!=R::Pending || writer_.writing()){ return S::Conflict; }
		if(req.path.equals("/api/v1/history-cancel")){
			writer_.cancel(); result_=R::Aborted; return S::Ok;
		}
		if(req.path.equals("/api/v1/history-auth-begin")){
			if(!out || capacity<4){ return S::Invalid; }
			const auto auth=writer_.beginReauth(peer,id,now); if(!auth){ return S::Denied; }
			reservationConnection_=peer.connection; imageWrite32(out,auth); written=4; return S::Ok;
		}
		if(!peer.connection || !out || capacity<1){ return S::Invalid; }
		reservationConnection_=0;
		result_=writer_.confirm(peer,id,true,clock,guard);
		if(result_==R::Pending && writer_.writing()){ commitConnection_=peer.connection; }
		out[0]=wire(result_); written=1; return S::Ok;
	}
	// 共通ルーターの応答送信時に、対象と現在の権限を再確認する。要求番号はルーターで拘束する。
	bool permit(const ManagerHttpPeer& peer,std::uint32_t now){
		poll(now);
		if(!peer.connection || !same(peer,target_,now)){ return false; }
		if(peer.connection==commitConnection_){ return result_==R::Pending && writer_.writing() && !delivered_; }
		return true;
	}
	// 確認を実行した単一TCP要求の配送完了だけを外側の信頼済み通信層から受理する。
	bool responseComplete(std::uint64_t connection,bool delivered,std::uint32_t now){
		poll(now);
		// 準備・再認証開始の応答を失った場合も、識別できない予約を取り消す。
		if(connection && connection==reservationConnection_){
			reservationConnection_=0;
			if(!delivered && result_==R::Pending && !writer_.writing()){ writer_.cancel(); result_=R::Aborted; }
			return false;
		}
		if(!connection || connection!=commitConnection_ || !same(peer_,target_,now) || !writer_.writing() || result_!=R::Pending || delivered_){ return false; }
		commitConnection_=0;
		if(!delivered){ writer_.cancel(); result_=R::Aborted; return false; }
		delivered_=true; return true;
	}
	// 既存の論理チャネル・対象指定の入口も確認要求番号を省略できない。
	bool responseComplete(const ManagerHttpPeer& peer,std::uint64_t target,bool delivered,std::uint32_t now){
		poll(now); if(!same(peer,target,now)){ return false; }
		return responseComplete(peer.connection,delivered,now);
	}
	// 受信処理から呼ばない。共有Flash許可・走査・USBの状態は外側タスクの新しい証拠で確認する。
	template<class Clock,class Guard,class Current> void advance(Clock clock,Guard guard,Current current){
		poll(clock()); if(result_!=R::Pending || !writer_.writing() || !delivered_){ return; }
		result_=writer_.advance(clock,guard,current);
	}
};
}

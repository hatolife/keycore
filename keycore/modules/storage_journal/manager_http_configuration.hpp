#pragma once
#include <history_configuration_transaction.hpp>
#include <keycore/manager_http.hpp>
#include <keycore/manager_http_peer.hpp>
#include <keycore/manager_http_response.hpp>
#include <keycore/manager_write_coordinator.hpp>
namespace keycore {
// 検証済みのHTTP論理チャネル専用。KCHIを一体の設定候補として扱い、Flashは変更しない。
// 同一の設定実行文脈で使用し、他の設定経路も同じCoordinatorで排他する。
template<class Runtime> class ManagerHttpConfiguration {
	using S=ManagerHttpStatus;
	using R=TransactionResult;
	ManagerAccess& access_;
	ManagerWriteCoordinator& coordinator_;
	HistoryConfigurationTransaction<Runtime> tx_;
	typename Runtime::Legacy& scratch_;
	const std::uint32_t board_;
	ManagerWriteTarget pending_{};
	std::uint64_t reservationConnection_=0; // 予約失効後も配送完了まで識別番号を保持する。
	ManagerTransport transport_=ManagerTransport::Http;
	ManagerHttpPeer basePeer_{};
	std::uint64_t baseSerial_=0,baseId_=0,baseFido_=0;
	bool baseDelivered_=false;
	static std::uint64_t readId(const char* p){ std::uint64_t v=0; for(unsigned i=0;i<8;++i){ v|=std::uint64_t(static_cast<unsigned char>(p[i]))<<(8*i); } return v; }
	static void writeId(std::uint8_t* p,std::uint64_t v){ for(unsigned i=0;i<8;++i){ p[i]=static_cast<std::uint8_t>(v>>(8*i)); } }
	bool allowed(const ManagerHttpPeer& p) const{
		return p.usbManagement && p.channel && p.generation && (p.transport==ManagerTransport::Http || p.transport==ManagerTransport::VerifiedHttps) && access_.admit(ManagerOperation::ReadKeymap,{p.transport,false,false,false,false,p.generation});
	}
	bool same(const ManagerHttpPeer& p) const{ return pending_.target && pending_.generation==p.generation && pending_.channel==p.channel && transport_==p.transport; }
	bool sameBase(const ManagerHttpPeer& p) const{ return baseId_ && basePeer_.channel==p.channel && basePeer_.generation==p.generation && basePeer_.transport==p.transport; }
	void clearBase(){ basePeer_={}; baseId_=baseFido_=0; baseDelivered_=false; }
	void cancel(){ if(pending_.target){ coordinator_.cancelReservation(pending_); } pending_={}; clearBase(); tx_.abort(); }
	// 4096BのHTTP本文上限内で全画像比較を維持する。小さい従来画像の通信仕様は変更しない。
	static constexpr bool splitPrepare(){ return HistoryConfigurationTransaction<Runtime>::imageSize()>2048; }
	static S status(R r){
		switch(r){
		case R::Ok: return S::Ok;
		case R::Invalid: return S::Invalid;
		case R::Busy: return S::Busy;
		case R::Conflict: return S::Conflict;
		default: return S::Denied;
		}
	}
public:
	ManagerHttpConfiguration(Runtime& runtime,typename Runtime::Legacy& scratch,std::uint32_t board,ManagerAccess& access,ManagerWriteCoordinator& coordinator):access_(access),coordinator_(coordinator),tx_(runtime,board,30000),scratch_(scratch),board_(board){}
	ManagerHttpConfiguration(const ManagerHttpConfiguration&)=delete;
	ManagerHttpConfiguration& operator=(const ManagerHttpConfiguration&)=delete;
	static bool matches(const ManagerHttpRequest& req){ return req.post && (req.path.equals("/api/v1/configuration") || req.path.equals("/api/v1/configuration-prepare") || req.path.equals("/api/v1/configuration-prepare-edit") || req.path.equals("/api/v1/configuration-auth-begin") || req.path.equals("/api/v1/configuration-commit") || req.path.equals("/api/v1/configuration-cancel") || (splitPrepare() && (req.path.equals("/api/v1/configuration-prepare-base") || req.path.equals("/api/v1/configuration-prepare-candidate")))); }
	void poll(std::uint32_t now){
		if(pending_.target && (!coordinator_.reservationValid(pending_,now) || tx_.tick(access_.generation(),now,true,true)!=R::Ok)){ cancel(); }
		if(baseId_ && (!allowed(basePeer_) || baseFido_!=coordinator_.fidoGeneration() || tx_.tick(access_.generation(),now,true,true)!=R::Ok)){ cancel(); }
	}
	void channelClosed(std::uint64_t channel){ if(channel && (pending_.channel==channel || (baseId_ && basePeer_.channel==channel))){ cancel(); } coordinator_.channelClosed(channel); }
	// 共通ルーターに拘束された要求の送信直前に権限と予約を再検査する。
	bool permit(const ManagerHttpPeer& peer,std::uint32_t now){
		poll(now);
		if(!peer.connection || !allowed(peer)){ return false; }
		return peer.connection!=reservationConnection_ || same(peer) || sameBase(peer);
	}
	// 準備・再認証開始の応答が未配送なら、一致する予約と再認証を取り消す。
	void responseComplete(std::uint64_t connection,bool delivered,std::uint32_t now){
		poll(now);
		if(!connection || connection!=reservationConnection_){ return; }
		reservationConnection_=0;
		if(!delivered){ cancel(); }else if(baseId_){ baseDelivered_=true; }
	}
	// idleは実入力停止の証拠とし、物理承認待ちの候補準備には要求しない。
	ManagerHttpStatus dispatch(const ManagerHttpRequest& req,const ManagerHttpPeer& peer,std::uint32_t now,bool idle,std::uint8_t* out,std::size_t capacity,std::size_t& written){
		written=0; poll(now);
		if(!matches(req)){ return S::NotFound; }
		if(!allowed(peer)){ return S::Denied; }
		if((req.body.size && !req.body.data) || !board_){ return S::Invalid; }
		if(req.path.equals("/api/v1/configuration")){
			if(req.body.size || !out || capacity<tx_.imageSize()){ return S::Invalid; }
			// 二段階予約の基準画像が残る間は読戻しで予約解消を誤認させない。
			if(baseId_){ return S::Busy; }
			const auto ticket=coordinator_.beginRead(now); if(!ticket){ return S::Busy; }
			const bool ok=tx_.read(scratch_,out,capacity);
			coordinator_.finishRead(ticket);
			if(!ok){ return S::Invalid; }
			written=tx_.imageSize(); return S::Ok;
		}
		if(splitPrepare() && req.path.equals("/api/v1/configuration-prepare-base")){
			if(pending_.target || baseId_){ return S::Busy; }
			const auto size=tx_.imageSize();
			if(!peer.connection || !out || capacity<8 || req.body.size!=size || baseSerial_==UINT64_MAX || !coordinator_.fidoGeneration()){ return S::Invalid; }
			const auto ticket=coordinator_.beginRead(now); if(!ticket){ return S::Busy; }
			const auto started=tx_.begin(board_,size,peer.generation,now,true,true,scratch_);
			const bool matched=started==R::Ok && tx_.matchesBaseline(reinterpret_cast<const std::uint8_t*>(req.body.data),size);
			const bool released=coordinator_.finishRead(ticket);
			if(!matched || !released){ cancel(); return started==R::Ok?S::Conflict:status(started); }
			// 基準画像だけでは書込み予約も物理承認対象も作らない。
			basePeer_=peer; baseId_=++baseSerial_; baseFido_=coordinator_.fidoGeneration(); baseDelivered_=false;
			reservationConnection_=peer.connection; writeId(out,baseId_); written=8; return S::Ok;
		}
		if(splitPrepare() && req.path.equals("/api/v1/configuration-prepare-candidate")){
			if(!sameBase(peer) || !baseDelivered_){ return S::Denied; }
			const auto size=tx_.imageSize();
			if(!peer.connection || !out || capacity<8 || req.body.size!=size+8 || readId(req.body.data)!=baseId_){ cancel(); return S::Invalid; }
			const auto* data=reinterpret_cast<const std::uint8_t*>(req.body.data)+8;
			if(tx_.append(0,data,size,peer.generation,now,true,true)!=R::Ok || !tx_.readyToCommit()){ cancel(); return S::Conflict; }
			// 候補全体が固定・検証された時点で初めて新規の物理承認対象を発行する。
			if(!coordinator_.reserveNew(ManagerWriteKind::Apply,peer.channel,peer.transport,now,pending_)){ cancel(); return S::Denied; }
			clearBase(); transport_=peer.transport; reservationConnection_=peer.connection; writeId(out,pending_.target); written=8; return S::Ok;
		}
		if(baseId_ && req.path.equals("/api/v1/configuration-cancel")){
			if(!sameBase(peer) || !baseDelivered_ || req.body.size!=8 || readId(req.body.data)!=baseId_){ return S::Denied; }
			cancel(); return S::Ok;
		}
		const bool compare=req.path.equals("/api/v1/configuration-prepare-edit");
		if(compare || req.path.equals("/api/v1/configuration-prepare")){
			if(pending_.target || baseId_){ return S::Busy; }
			const auto size=tx_.imageSize();
			if(!out || capacity<8 || req.body.size!=size*(compare?2:1)){ return S::Invalid; }
			if(!coordinator_.reserveNew(ManagerWriteKind::Apply,peer.channel,peer.transport,now,pending_)){ return S::Denied; }
			transport_=peer.transport;
			// 受信本文は借用せず、基準と候補の両方を内部へ固定する。
			if(tx_.begin(board_,size,peer.generation,now,true,true,scratch_)!=R::Ok){ cancel(); return S::Invalid; }
			const auto* data=reinterpret_cast<const std::uint8_t*>(req.body.data);
			if(compare && !tx_.matchesBaseline(data,size)){ cancel(); return S::Conflict; }
			if(compare){ data+=size; }
			if(tx_.append(0,data,size,peer.generation,now,true,true)!=R::Ok || !tx_.readyToCommit()){ cancel(); return S::Invalid; }
			reservationConnection_=peer.connection; writeId(out,pending_.target); written=8; return S::Ok;
		}
		if(!same(peer)){ return S::Denied; }
		if(req.body.size!=8 || readId(req.body.data)!=pending_.target){ cancel(); return S::Denied; }
		if(req.path.equals("/api/v1/configuration-cancel")){ cancel(); return S::Ok; }
		if(req.path.equals("/api/v1/configuration-auth-begin")){
			if(!out || capacity<4){ return S::Invalid; }
			const auto auth=coordinator_.beginReauth(pending_,now); if(!auth){ return S::Denied; }
			reservationConnection_=peer.connection; imageWrite32(out,auth); written=4; return S::Ok;
		}
		if(!idle){ cancel(); return S::Busy; }
		const auto ticket=coordinator_.beginWrite(pending_,peer.transport,now); pending_={}; reservationConnection_=0;
		if(!ticket){ tx_.abort(); return S::Denied; }
		const auto result=tx_.commit(peer.generation,now,coordinator_.canContinue(ticket,now),idle);
		coordinator_.finishWrite(ticket);
		return status(result);
	}
};
}

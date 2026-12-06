#pragma once
#include <keycore/manager_http.hpp>
#include <keycore/manager_http_peer.hpp>
#include <keycore/manager_write_coordinator.hpp>
#include <keymap_transaction.hpp>
namespace keycore {
enum class ManagerKeymapResult : std::uint8_t { Ok, Invalid, Denied, Busy, Conflict, Unsupported };
// ManagerHttpSlotで検証済みの要求専用。peerとidleはUSB/TLS・入力処理が作成し、ホスト本文から取得しない。
// 既存のKCKM形式を利用し、準備とRAM適用を分離する。Flash保存はこの経路から実行しない。
template<std::size_t Actions> class ManagerHttpKeymap {
	DynamicKeymap& map_;
	const std::uint32_t board_;
	ManagerAccess& access_;
	ManagerWriteCoordinator& coordinator_;
	KeymapTransaction<Actions> transaction_;
	ManagerWriteTarget pending_{};
	std::uint64_t reservationConnection_=0; // 予約失効後も配送完了まで識別番号を保持する。
	ManagerTransport transport_=ManagerTransport::Http;
	static std::uint64_t readId(const char* p){ std::uint64_t v=0; for(unsigned i=0;i<8;++i){ v|=std::uint64_t(static_cast<unsigned char>(p[i]))<<(8*i); } return v; }
	static void writeId(std::uint8_t* p,std::uint64_t v){ for(unsigned i=0;i<8;++i){ p[i]=static_cast<std::uint8_t>(v>>(8*i)); } }
	bool peerAllowed(const ManagerHttpPeer& p) const{
		if(!p.usbManagement || !p.channel || !p.generation || (p.transport!=ManagerTransport::Http && p.transport!=ManagerTransport::VerifiedHttps)){ return false; }
		return access_.admit(ManagerOperation::ReadKeymap,{p.transport,false,false,false,false,p.generation});
	}
	bool samePeer(const ManagerHttpPeer& p) const{ return pending_.target && pending_.generation==p.generation && pending_.channel==p.channel && transport_==p.transport; }
	void cancel(){ if(pending_.target){ coordinator_.cancelReservation(pending_); } pending_={}; transaction_.abort(); }
public:
	ManagerHttpKeymap(DynamicKeymap& map,std::uint32_t board,ManagerAccess& access,ManagerWriteCoordinator& coordinator):map_(map),board_(board),access_(access),coordinator_(coordinator),transaction_(map,board,30000){}
	void poll(std::uint32_t now){ if(pending_.target && (!coordinator_.reservationValid(pending_,now) || transaction_.tick(access_.generation(),now,true,true)!=TransactionResult::Ok)){ cancel(); } }
	void channelClosed(std::uint64_t channel){ if(channel && pending_.channel==channel){ cancel(); } coordinator_.channelClosed(channel); }
	// 共通ルーターに拘束された要求の送信直前に権限と予約を再検査する。
	bool permit(const ManagerHttpPeer& peer,std::uint32_t now){
		poll(now);
		if(!peer.connection || !peerAllowed(peer)){ return false; }
		return peer.connection!=reservationConnection_ || samePeer(peer);
	}
	void responseComplete(std::uint64_t connection,bool delivered,std::uint32_t now){
		poll(now);
		if(!connection || connection!=reservationConnection_){ return; }
		reservationConnection_=0;
		if(!delivered){ cancel(); }
	}
	// 専用PIN等の再認証処理は同じ内部予約に対してのみ開始する。照合自体は所有者認証層が行う。
	std::uint32_t beginReauth(const ManagerHttpPeer& peer,std::uint64_t id,std::uint32_t now){
		poll(now); if(!peerAllowed(peer) || !samePeer(peer) || id!=pending_.target){ return 0; }
		const auto auth=coordinator_.beginReauth(pending_,now);
		if(auth){ reservationConnection_=peer.connection; }
		return auth;
	}
	ManagerKeymapResult handle(const ManagerHttpRequest& request,const ManagerHttpPeer& peer,std::uint32_t now,bool idle,std::uint8_t* output,std::size_t capacity,std::size_t& written){
		using R=ManagerKeymapResult;
		written=0; poll(now);
		if(!peerAllowed(peer)){ return R::Denied; }
		if(!request.post){ return R::Unsupported; }
		if(request.body.size && !request.body.data){ return R::Invalid; }
		if(!board_ || keymapImageSize(map_)!=transaction_.imageSize()){ return R::Invalid; }
		if(request.path.equals("/api/v1/keymap")){
			if(request.body.size || !output || capacity<transaction_.imageSize()){ return R::Invalid; }
			// KCHI・履歴と同じ読取り排他を使用し、FIDOや保存予約中の読取りを拒否する。
			const auto ticket=coordinator_.beginRead(now); if(!ticket){ return R::Busy; }
			const bool ok=saveKeymap(map_,board_,output,transaction_.imageSize());
			if(!coordinator_.finishRead(ticket) || !ok){ return R::Invalid; }
			written=transaction_.imageSize(); return R::Ok;
		}
		if(request.path.equals("/api/v1/apply-prepare")){
			if(pending_.target){ return R::Busy; }
			const auto* data=reinterpret_cast<const std::uint8_t*>(request.body.data);
			if(!output || capacity<8 || !validateKeymapImage(map_,board_,data,request.body.size)){ return R::Invalid; }
			if(!coordinator_.reserveNew(ManagerWriteKind::Apply,peer.channel,peer.transport,now,pending_)){ return R::Denied; }
			transport_=peer.transport;
			// この区間は候補と基準のRAMコピーだけを行う。実適用時まで入力停止を要求しない。
			if(transaction_.begin(board_,request.body.size,peer.generation,now,true,true)!=TransactionResult::Ok || transaction_.append(0,data,request.body.size,peer.generation,now,true,true)!=TransactionResult::Ok){ cancel(); return R::Invalid; }
			reservationConnection_=peer.connection; writeId(output,pending_.target); written=8; return R::Ok;
		}
		const bool commit=request.path.equals("/api/v1/apply-commit"),abort=request.path.equals("/api/v1/apply-cancel");
		if(!commit && !abort){ return R::Unsupported; }
		if(!samePeer(peer)){ return R::Denied; }
		if(request.body.size!=8 || readId(request.body.data)!=pending_.target){ cancel(); return R::Denied; }
		if(abort){ cancel(); return R::Ok; }
		if(!idle){ cancel(); return R::Busy; }
		const auto ticket=coordinator_.beginWrite(pending_,peer.transport,now); pending_={}; reservationConnection_=0;
		if(!ticket){ transaction_.abort(); return R::Denied; }
		const auto result=transaction_.commit(peer.generation,now,coordinator_.canContinue(ticket,now),idle);
		coordinator_.finishWrite(ticket);
		if(result==TransactionResult::Ok){ return R::Ok; }
		if(result==TransactionResult::Conflict){ return R::Conflict; }
		if(result==TransactionResult::Busy){ return R::Busy; }
		if(result==TransactionResult::Invalid){ return R::Invalid; }
		return R::Denied;
	}
};
}

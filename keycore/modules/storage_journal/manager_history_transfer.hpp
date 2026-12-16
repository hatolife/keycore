#pragma once
#include <manager_history_restore_context.hpp>
#include <keycore/manager_http_peer.hpp>
#include <keycore/manager_write_coordinator.hpp>
#include <secret_buffer.hpp>
#include <algorithm>
#include <array>
namespace keycore {
// 評価用の単一世代/全履歴転送。暗号化バックアップファイルの形式とは独立し、製品の鍵配信経路を登録しない。
// 信頼済みHTTPS応答の内部処理だけがgrantを同期的に借用する。鍵・平文のポインタ保持は禁止する。
enum class HistoryTransferPurpose:std::uint8_t { Incoming=1,PreviousEntry=2,PreviousHistory=3 };
class ManagerHistoryTransfer:public ManagerHistoryFrameSizes {
public:
	using Header=std::array<std::uint8_t,HeaderBytes>;
private:
	enum class Phase { Empty,Delivery,Ready,Using };
	ManagerAccess& access_; ManagerOwnerSession& owner_; ManagerWriteCoordinator& coordinator_;
	const std::uint64_t device_;
	SecretBuffer<32> key_;
	Header header_{}; ManagerHistoryRestoreContext context_{};
	HistoryTransferPurpose purpose_=HistoryTransferPurpose::Incoming;
	std::uint64_t serial_=0,id_=0,connection_=0,fido_=0;
	std::uint32_t started_=0;
	std::size_t length_=0;
	Phase phase_=Phase::Empty;
	bool busy_=false;
	struct Busy { bool& flag; ~Busy(){ flag=false; } };
	struct Failure { ManagerHistoryTransfer& self; bool ok=false; ~Failure(){ if(!ok){ self.cancel(); } } };
	static bool nonzero(const std::uint8_t* p,std::size_t n){ std::uint8_t v=0; for(std::size_t i=0;i<n;++i){ v|=p[i]; } return v!=0; }
	static void put(std::uint8_t* p,std::uint64_t value,unsigned n){ for(unsigned i=0;i<n;++i){ p[i]=static_cast<std::uint8_t>(value>>(8*i)); } }
	static bool supported(const ManagerHistoryRestoreContext& c,HistoryTransferPurpose purpose,std::size_t n){
		if(!c.valid()){ return false; }
		// 追加と全置換の事前証明は全履歴。単一上書きの証明との相互流用を許可しない。
		if(purpose==HistoryTransferPurpose::PreviousHistory){ return !c.destination && n==WholeBytes; }
		if(c.whole){ return purpose==HistoryTransferPurpose::Incoming && n==WholeBytes; }
		return (n==2032 || n==3152) && (purpose==HistoryTransferPurpose::Incoming || (purpose==HistoryTransferPurpose::PreviousEntry && c.destination));
	}
	bool samePeer(const ManagerHttpPeer& p) const{ return p.connection && p.channel==context_.channel && p.generation==context_.generation && p.usbManagement && p.transport==ManagerTransport::VerifiedHttps; }
	bool live(std::uint32_t now){ return phase_!=Phase::Empty && context_.device==device_ && access_.mode()==ManagerMode::Secure && access_.generation()==context_.generation && owner_.sessionId(context_.channel,now)==context_.session && coordinator_.usesOwner(access_,owner_) && coordinator_.fidoGeneration()==fido_ && now-started_<30000u; }
	static Header encode(const ManagerHistoryRestoreContext& c,HistoryTransferPurpose purpose,std::size_t length,std::uint64_t id){
		Header h{{0x80,'K','R','T',1,static_cast<std::uint8_t>(purpose),static_cast<std::uint8_t>(c.whole),0}};
		put(h.data()+8,c.device,8); put(h.data()+16,c.channel,8); put(h.data()+24,c.generation,4); put(h.data()+28,c.session,4); put(h.data()+32,c.revision,4); put(h.data()+36,c.destination,4); put(h.data()+40,length,4); put(h.data()+44,id,8); return h;
	}
public:
	ManagerHistoryTransfer(ManagerAccess& access,ManagerOwnerSession& owner,ManagerWriteCoordinator& coordinator,std::uint64_t device):access_(access),owner_(owner),coordinator_(coordinator),device_(device){}
	ManagerHistoryTransfer(const ManagerHistoryTransfer&)=delete;
	ManagerHistoryTransfer& operator=(const ManagerHistoryTransfer&)=delete;
	void cancel(){ key_.clear(); header_.fill(0); context_={}; id_=connection_=fido_=started_=length_=0; phase_=Phase::Empty; }
	void channelClosed(std::uint64_t channel){ if(channel && channel==context_.channel){ cancel(); } }
	template<class Permit> bool poll(std::uint32_t now,Permit permit){ if(!live(now) || !permit(context_) || !live(now)){ cancel(); return false; } return true; }
	// 一回の暗号化に専用の暗号乱数鍵とnonceを発行する。RNG失敗時は鍵配信を行わない。
	template<class Clock,class Permit,class Rng,class Grant> std::uint64_t issue(const ManagerHttpPeer& peer,const ManagerHistoryRestoreContext& context,HistoryTransferPurpose purpose,std::size_t length,Clock clock,Permit permit,Rng rng,Grant grant){
		if(busy_ || phase_!=Phase::Empty || serial_==UINT64_MAX || !supported(context,purpose,length)){ return 0; }
		busy_=true; Busy busy{busy_}; Failure failure{*this}; context_=context; purpose_=purpose; length_=length; started_=clock(); fido_=coordinator_.fidoGeneration(); connection_=peer.connection; id_=++serial_; phase_=Phase::Delivery;
		const auto id=id_;
		if(!fido_ || !samePeer(peer) || !poll(clock(),permit)){ cancel(); return 0; }
		header_=encode(context,purpose,length,id);
		if(!rng(key_.data(),key_.size()) || !nonzero(key_.data(),key_.size()) || !rng(header_.data()+52,12) || !nonzero(header_.data()+52,12) || !poll(clock(),permit) || id_!=id){ cancel(); return 0; }
		if(!grant(header_,static_cast<const SecretBuffer<32>&>(key_)) || !poll(clock(),permit) || id_!=id){ cancel(); return 0; }
		failure.ok=true; return id;
	}
	// 送信の各断片直前に同じ発行・接続・承認を再確認する。ACK前には復号を許可しない。
	template<class Permit> bool delivering(std::uint64_t id,const ManagerHttpPeer& p,std::uint32_t now,Permit permit){
		return !busy_ && phase_==Phase::Delivery && id && id==id_ && p.connection==connection_ && samePeer(p) &&
			poll(now,permit) && phase_==Phase::Delivery && id==id_ && p.connection==connection_ && samePeer(p);
	}
	// 発行応答の配送完了だけを受理する。別TCP要求の応答を鍵有効化に流用しない。
	template<class Clock,class Permit> bool delivered(std::uint64_t id,const ManagerHttpPeer& peer,bool success,Clock clock,Permit permit){
		if(busy_ || phase_!=Phase::Delivery || !id || id!=id_ || peer.connection!=connection_){ return false; }
		busy_=true; Busy busy{busy_}; Failure failure{*this};
		if(!success || !samePeer(peer) || !poll(clock(),permit)){ cancel(); return false; }
		phase_=Phase::Ready; connection_=0; failure.ok=true; return true;
	}
	// 認証タグ検証後のみ平文を一度借用させる。成功・失敗・失効時に鍵と作業領域を消去する。
	template<std::size_t N,class Clock,class Permit,class Aead,class Visit> bool open(const ManagerHistoryRestoreContext& context,HistoryTransferPurpose purpose,const std::uint8_t* image,std::size_t size,std::array<std::uint8_t,N>& scratch,Clock clock,Permit permit,Aead& aead,Visit visit){
		static_assert(N==2032 || N==3152 || N==WholeBytes,"unsupported history transfer size");
		if(busy_){ return false; }
		if(image && size){ const auto a=reinterpret_cast<std::uintptr_t>(scratch.data()),b=reinterpret_cast<std::uintptr_t>(image); if(b>=a?b-a<N:a-b<size){ return false; } }
		busy_=true; Busy busy{busy_};
		struct Wipe { std::array<std::uint8_t,N>& bytes; ~Wipe(){ mbedtls_platform_zeroize(bytes.data(),bytes.size()); } } wipe{scratch};
		mbedtls_platform_zeroize(scratch.data(),N);
		if(phase_!=Phase::Ready || !(context==context_) || purpose!=purpose_){ return false; }
		const auto id=id_;
		struct Cancel { ManagerHistoryTransfer& self; ~Cancel(){ self.cancel(); } } cleanup{*this};
		if(length_!=N || !image || size!=HeaderBytes+N+TagBytes || !poll(clock(),permit) || !std::equal(header_.begin(),header_.end(),image)){ return false; }
		phase_=Phase::Using;
		const bool ok=aead.open(key_.data(),header_.data()+52,header_.data(),HeaderBytes,image+HeaderBytes,N,image+HeaderBytes+N,scratch.data()); key_.clear();
		if(!ok || !poll(clock(),permit) || id!=id_){ return false; }
		return visit(static_cast<const std::array<std::uint8_t,N>&>(scratch)) && poll(clock(),permit) && id==id_;
	}
};
}

#pragma once
#include "manager_client_registry.hpp"
#include <keycore/manager_access.hpp>
namespace keycore {
// Peerは相互TLS・個体信頼を検証した内部接続層だけが生成する。外部の要求本文を使わない。
struct ManagerClientPeer {
	ManagerClientFingerprint fingerprint{};
	std::uint64_t channel=0;
	std::uint32_t generation=0;
	ManagerTransport transport=ManagerTransport::Http;
};
// 接続認証・登録認可と用途別解除を結合する評価用境界。秘密出力の実行・消去は外側が担当する。
template<std::size_t Slots> class ManagerClientGate {
	ManagerAccess& access_;
	ManagerClientSession<Slots> session_;
	ManagerClientPeer peer_{};
	std::uint32_t started_=0,activity_=0,last_=0;
	std::uint64_t pending_=0,record_=0,lease_=0;
	ManagerOperation operation_=ManagerOperation::PublicInfo;
	static bool resource(ManagerOperation op,ManagerClientResource& out){
		if(op==ManagerOperation::ReadOtpCode){ out=ManagerClientResource::OtpCode; return true; }
		if(op==ManagerOperation::ReadPassword){ out=ManagerClientResource::Password; return true; }
		return false;
	}
	bool peerAllowed(const ManagerClientPeer& p) const{ return p.channel && p.generation && p.transport==ManagerTransport::PairedEncrypted && p.generation==access_.generation() && access_.mode()==ManagerMode::Paired; }
	template<class Live,class Load> bool current(std::uint32_t now,Live live,Load load){
		if(!peerAllowed(peer_) || now-last_>=0x80000000u || now-started_>=1800000u || now-activity_>=300000u || !live(peer_) || !session_.live(peer_.channel,peer_.generation,load)){ close(); return false; }
		last_=now; return true;
	}
public:
	explicit ManagerClientGate(ManagerAccess& access):access_(access){}
	ManagerClientGate(const ManagerClientGate&)=delete;
	ManagerClientGate& operator=(const ManagerClientGate&)=delete;
	void close(){ session_.close(); peer_={}; started_=activity_=last_=0; pending_=record_=lease_=0; operation_=ManagerOperation::PublicInfo; }
	template<class Live,class Load> bool begin(const ManagerClientPeer& p,std::uint32_t now,Live live,Load load){
		if(peer_.channel || !peerAllowed(p) || !live(p) || !session_.begin(p.fingerprint,p.channel,p.generation,load)){ return false; }
		peer_=p; started_=activity_=last_=now; return true;
	}
	// 受信待機中にも登録世代・接続・期限を検査する。
	template<class Live,class Load> bool poll(std::uint32_t now,Live live,Load load){ return current(now,live,load); }
	// Leaseは同じ接続・用途・対象の現在の解除世代を返す。登録認可を鍵解除の代替にしない。
	template<class Live,class Load,class Lease> bool admit(std::uint64_t channel,std::uint64_t sequence,ManagerOperation op,std::uint64_t record,std::uint32_t now,Live live,Load load,Lease lease){
		ManagerClientResource kind{};
		if(!current(now,live,load) || channel!=peer_.channel || pending_ || !resource(op,kind) || !access_.admit(op,{peer_.transport,false,false,false,true,peer_.generation})){ return false; }
		if(!session_.admit(channel,peer_.generation,sequence,kind,record,load)){ return false; }
		const auto generation=lease(peer_,kind,record);
		if(!generation || !current(now,live,load)){ session_.finish(sequence); return false; }
		pending_=sequence; operation_=op; record_=record; lease_=generation; activity_=now; return true;
	}
	// 実行前・不可逆処理前・配送前に同じ要求と同じ解除世代を検証する。
	template<class Live,class Load,class Lease> bool permit(std::uint64_t channel,std::uint64_t sequence,std::uint32_t now,Live live,Load load,Lease lease){
		if(!current(now,live,load) || channel!=peer_.channel || !sequence || sequence!=pending_){ return false; }
		ManagerClientResource kind{};
		if(!resource(operation_,kind) || !access_.admit(operation_,{peer_.transport,false,false,false,true,peer_.generation}) || !session_.permit(channel,peer_.generation,sequence,load) || lease(peer_,kind,record_)!=lease_){ close(); return false; }
		return true;
	}
	bool finish(std::uint64_t channel,std::uint64_t sequence){
		if(channel!=peer_.channel || !sequence || sequence!=pending_ || !session_.finish(sequence)){ return false; }
		pending_=record_=lease_=0; operation_=ManagerOperation::PublicInfo; return true;
	}
};
}

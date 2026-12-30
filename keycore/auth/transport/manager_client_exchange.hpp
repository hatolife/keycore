#pragma once
#include "manager_client_gate.hpp"
#include "../secret/secret_buffer.hpp"
#include <keycore/manager_http_slot.hpp>
#include <keycore/manager_http_response.hpp>
namespace keycore {
// Paired専用の単一HTTPS交換。Host/Origin/CSRFは信頼済み内部経路が設定し、接続終了まで有効とする。
// Live/Load/Leaseは既存の通信・保護登録・独立解除を検証する。コールバックは同期・非再入とする。
// TLS受信・送信・実TCP配送は外側が担当し、失敗時は接続と未配送暗号文を破棄する。
enum class ManagerClientSend { Pending, Written, Failed };
template<std::size_t Slots,std::size_t Capacity=2048,std::size_t MaxSecret=256> class ManagerClientExchange {
	static_assert(MaxSecret>0 && MaxSecret<=ManagerHttpResponse::MaxBody,"invalid secret response size");
	ManagerAccess& access_;
	ManagerClientGate<Slots> gate_;
	ManagerHttpSlot<Capacity> slot_;
	ManagerClientPeer peer_{};
	SecretBuffer<ManagerHttpResponse::MaxHeader+MaxSecret> response_;
	std::size_t size_=0,sent_=0;
	std::uint64_t sequence_=0;
	enum class State { Idle, Receiving, Sending, AwaitDelivery } state_=State::Idle;
	static std::uint64_t read64(const char* p){ std::uint64_t value=0; for(unsigned i=0;i<8;++i){ value|=std::uint64_t(static_cast<unsigned char>(p[i]))<<(8*i); } return value; }
	static bool request(const ManagerHttpRequest& req,ManagerOperation& op,std::uint64_t& sequence,std::uint64_t& record){
		if(!req.post || req.body.size!=16 || !req.body.data){ return false; }
		if(req.path.equals("/api/v1/paired-otp")){ op=ManagerOperation::ReadOtpCode; }
		else if(req.path.equals("/api/v1/paired-password")){ op=ManagerOperation::ReadPassword; }
		else{ return false; }
		sequence=read64(req.body.data); record=read64(req.body.data+8); return sequence && record;
	}
	// OTP経路の応答は6桁または8桁のASCII数字に限定する。
	static bool validResponse(ManagerOperation op,const std::uint8_t* data,std::size_t size){
		if(op!=ManagerOperation::ReadOtpCode){ return true; }
		if(size!=6 && size!=8){ return false; }
		for(std::size_t i=0;i<size;++i){ if(data[i]<'0' || data[i]>'9'){ return false; } }
		return true;
	}
	template<class Live> bool connection(std::uint32_t now,Live live){ return peer_.channel && access_.mode()==ManagerMode::Paired && peer_.generation==access_.generation() && live(peer_) && slot_.poll(peer_.generation,now); }
	// 解除の照合には外部の確定記録を読む時間もかかる。照合中の失効と期限を送信前に再検査する。
	template<class Clock,class Live,class Load,class Lease> bool permitted(Clock now,Live live,Load load,Lease lease){
		if(!connection(now(),live) || !gate_.permit(peer_.channel,sequence_,now(),live,load,lease) ||
			!gate_.poll(now(),live,load)){ return false; }
		return peer_.channel && access_.mode()==ManagerMode::Paired && peer_.generation==access_.generation() &&
			live(peer_) && slot_.poll(peer_.generation,now());
	}
public:
	explicit ManagerClientExchange(ManagerAccess& access):access_(access),gate_(access){}
	ManagerClientExchange(const ManagerClientExchange&)=delete;
	ManagerClientExchange& operator=(const ManagerClientExchange&)=delete;
	void close(){ response_.clear(); slot_.cancel(); gate_.close(); peer_={}; size_=sent_=0; sequence_=0; state_=State::Idle; }
	template<class Live,class Load> bool begin(const ManagerClientPeer& peer,std::uint32_t now,ManagerHttpPolicy policy,Live live,Load load){
		if(state_!=State::Idle || !policy.host || !*policy.host || !policy.origin || std::strncmp(policy.origin,"https://",8)!=0 || !policy.csrf || std::strlen(policy.csrf)!=32 || policy.maxBody!=16 || policy.historyPage){ return false; }
		unsigned nonzero=0; for(unsigned i=0;i<32;++i){ const char c=policy.csrf[i]; if(!((c>='0' && c<='9') || (c>='a' && c<='f'))){ return false; } nonzero|=static_cast<unsigned>(c!='0'); } if(!nonzero){ return false; }
		if(!gate_.begin(peer,now,live,load)){ return false; }
		if(!slot_.begin(peer.channel,peer.generation,now,policy)){ close(); return false; }
		peer_=peer; state_=State::Receiving; return true;
	}
	// 入力が途切れている間も受信期限を検査する。
	template<class Live,class Load> bool receivingValid(std::uint32_t now,Live live,Load load){ if(state_!=State::Receiving || !connection(now,live) || !gate_.poll(now,live,load)){ close(); return false; } return true; }
	template<class Live> ManagerHttpResult append(std::uint32_t now,const char* data,std::size_t size,Live live){
		using R=ManagerHttpResult;
		if(state_!=State::Receiving || !connection(now,live)){ close(); return R::Forbidden; }
		const auto result=slot_.append(peer_.channel,peer_.generation,now,data,size);
		if(result!=R::Ok && result!=R::Incomplete){ close(); }
		return result;
	}
	// Readは同じ記録だけを読み、不可逆処理前にもguardを呼ぶ。HOTP等の確定は既存保護保存に委譲する。
	// 失敗応答に秘密を含めない。外側は失敗時に接続を閉じる。
	template<class Clock,class Live,class Load,class Lease,class Read> bool execute(Clock now,Live live,Load load,Lease lease,Read read){
		if(state_!=State::Receiving || !connection(now(),live)){ close(); return false; }
		ManagerHttpRequest req; ManagerOperation op{}; std::uint64_t record=0;
		if(!slot_.take(peer_.channel,peer_.generation,now(),req) || !request(req,op,sequence_,record) || !slot_.release(peer_.channel,peer_.generation) || !gate_.admit(peer_.channel,sequence_,op,record,now(),live,load,lease)){ close(); return false; }
		const auto guard=[&](){ return permitted(now,live,load,lease); };
		SecretBuffer<MaxSecret> body; std::size_t written=0,header=0;
		if(!guard() || !read(op,record,body.data(),body.size(),written,guard) || !written || written>body.size() || !validResponse(op,body.data(),written) || !guard() || !ManagerHttpResponse::binary(ManagerHttpStatus::Ok,written,reinterpret_cast<char*>(response_.data()),ManagerHttpResponse::MaxHeader,header)){ close(); return false; }
		std::copy_n(body.data(),written,response_.data()+header); size_=header+written; state_=State::Sending; return true;
	}
	// WANT時は同じポインタ・長さ・内容を保持する。実配送が完了するまでは認可を消費しない。
	template<class Clock,class Live,class Load,class Lease,class Send> ManagerClientSend step(Clock now,Live live,Load load,Lease lease,Send send){
		using R=ManagerClientSend;
		const auto guard=[&](){ return permitted(now,live,load,lease); };
		if(state_!=State::Sending || !guard()){ close(); return R::Failed; }
		std::size_t count=0; const auto result=send(static_cast<const std::uint8_t*>(response_.data())+sent_,size_-sent_,count);
		if(!guard() || (result==R::Pending && count) || (result==R::Written && (!count || count>size_-sent_)) || (result!=R::Written && result!=R::Pending)){ close(); return R::Failed; }
		if(result==R::Written){ sent_+=count; if(sent_==size_){ response_.clear(); state_=State::AwaitDelivery; } }
		return result;
	}
	bool awaitingDelivery() const{ return state_==State::AwaitDelivery; }
	// 暗号文キューを送る直前にも呼ぶ。失効後の再許可は行わない。
	template<class Clock,class Live,class Load,class Lease> bool permitDelivery(Clock now,Live live,Load load,Lease lease){
		if((state_!=State::Sending && state_!=State::AwaitDelivery) || !permitted(now,live,load,lease)){ close(); return false; } return true;
	}
	template<class Clock,class Live,class Load,class Lease> bool complete(bool delivered,Clock now,Live live,Load load,Lease lease){
		const bool ok=delivered && awaitingDelivery() && permitDelivery(now,live,load,lease) && gate_.finish(peer_.channel,sequence_); close(); return ok;
	}
};
}

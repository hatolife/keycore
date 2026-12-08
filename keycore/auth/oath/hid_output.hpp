#pragma once
#include <array>
#include <cstddef>
#include <cstdint>
namespace keycore {
enum class OathHidResult : std::uint8_t { Idle, Pending, Sent, Aborted };
enum class OathHidCompletion : std::uint8_t { Pending, Delivered, Failed };
// Portは通常キーとの排他、無修飾状態、USB接続世代、転送完了の照合を保証する。
// finish(false)は保留転送の取消または排出と必要な全解放を保証する。接続変更後は全解放以外を送らない。
// 排出完了までPortは通常送信の排他を維持する。単一実行文脈で再入させない。
template<class Port> class OathHidSender {
	Port& port_;
	std::array<std::uint8_t,8> usages_{};
	std::uint64_t session_=0,started_=0,last_=0,ticket_=0;
	std::size_t count_=0,index_=0;
	bool release_=false;
	OathHidResult result_=OathHidResult::Idle;
	void wipe(){ volatile std::uint8_t* p=usages_.data(); for(std::size_t i=0;i<usages_.size();++i){ p[i]=0; } }
	OathHidResult finish(bool success){
		if(result_!=OathHidResult::Pending){ return result_; }
		port_.finish(session_,success); wipe(); session_=started_=last_=ticket_=0; count_=index_=0; release_=false;
		result_=success?OathHidResult::Sent:OathHidResult::Aborted; return result_;
	}
public:
	static constexpr std::uint64_t TimeoutMs=5000;
	explicit OathHidSender(Port& port):port_(port){}
	OathHidSender(const OathHidSender&)=delete;
	OathHidSender& operator=(const OathHidSender&)=delete;
	~OathHidSender(){ cancel(); wipe(); }
	OathHidResult result() const{ return result_; }
	void cancel(){ finish(false); }
	// 認可済みの6/8桁だけを借用し、取得処理は呼出し元の共通OATHゲートに限定する。
	template<class Guard> bool start(std::uint64_t session,std::uint64_t now,const std::uint8_t* digits,std::size_t count,Guard guard){
		if(result_==OathHidResult::Pending || !session || !digits || (count!=6 && count!=8)){ return false; }
		for(std::size_t i=0;i<count;++i){ if(digits[i]<'0' || digits[i]>'9'){ return false; } }
		if(!guard() || !port_.acquire(session)){ return false; }
		session_=session; started_=last_=now; count_=count; index_=0; ticket_=0; release_=false; result_=OathHidResult::Pending;
		for(std::size_t i=0;i<count;++i){ if(digits[i]=='0'){ usages_[i]=0x27; }else{ usages_[i]=static_cast<std::uint8_t>(0x1e + digits[i]-'1'); } }
		if(!guard() || !port_.live(session_)){ finish(false); return false; } return true;
	}
	// submitは一つの無修飾レポートを送信予約し、0なら送信不明または拒否として扱う。
	// completionは該当ticketの実転送結果を返す。数字の押下と全解放を交互に完了させる。
	template<class Guard,class CanPress> OathHidResult tick(std::uint64_t now,Guard guard,CanPress canPress){
		if(result_!=OathHidResult::Pending){ return result_; }
		if(now<last_ || now-started_>=TimeoutMs || !guard() || !port_.live(session_)){ return finish(false); } last_=now;
		if(ticket_){
			const auto state=port_.completion(session_,ticket_);
			if(state==OathHidCompletion::Pending){ return result_; }
			if(state!=OathHidCompletion::Delivered || !guard() || !port_.live(session_)){ return finish(false); }
			ticket_=0;
			if(release_){ release_=false; ++index_; if(index_==count_){ return finish(true); } }else{ release_=true; }
		}
		if(!guard() || !port_.live(session_)){ return finish(false); }
		// 一時的な入力証拠待ちでは新しい数字だけを保留し、押下済みのキーは解放する。
		if(!release_ && !canPress()){ return result_; }
		if(!guard() || !port_.live(session_)){ return finish(false); }
		ticket_=port_.submit(session_,release_?0:usages_[index_]);
		if(!ticket_){ return finish(false); } return result_;
	}
	template<class Guard> OathHidResult tick(std::uint64_t now,Guard guard){ return tick(now,guard,[](){ return true; }); }
};
}

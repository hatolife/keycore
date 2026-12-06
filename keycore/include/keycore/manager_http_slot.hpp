#pragma once
#include <keycore/manager_http.hpp>
namespace keycore {
// 固定長の単一受信枠。USB/TLS層で検証した接続番号と管理モード世代を渡す。
// policy内の文字列はbeginから終了まで不変・有効とし、信頼された設定層から取得する。
template<std::size_t Capacity=5120>
class ManagerHttpSlot {
	static_assert(Capacity>=1024 && Capacity<=20480,"invalid HTTP receive capacity");
	char bytes_[Capacity]{};
	std::size_t used_=0,expected_=0;
	std::uint64_t channel_=0;
	std::uint32_t generation_=0,started_=0,last_=0;
	ManagerHttpPolicy policy_{};
	ManagerHttpRequest request_{};
	enum class State : std::uint8_t { Idle, Receiving, Ready, Taken, Consumed };
	State state_=State::Idle;
	bool same(std::uint64_t channel,std::uint32_t generation) const{ return channel && channel_==channel && generation_==generation; }
	void wipeRequest(){ volatile char* p=bytes_; for(std::size_t i=0;i<used_;++i){ p[i]=0; } used_=expected_=0; request_={}; }
public:
	ManagerHttpSlot()=default;
	ManagerHttpSlot(const ManagerHttpSlot&)=delete;
	ManagerHttpSlot& operator=(const ManagerHttpSlot&)=delete;
	~ManagerHttpSlot(){ cancel(); }
	void cancel(){
		wipeRequest(); channel_=0; generation_=started_=last_=0; policy_={}; state_=State::Idle;
	}
	bool poll(std::uint32_t generation,std::uint32_t now){
		if(state_==State::Idle){ return false; }
		if(generation_!=generation || now-last_>=0x80000000u || now-started_>=5000u){ cancel(); return false; }
		last_=now; return true;
	}
	bool begin(std::uint64_t channel,std::uint32_t generation,std::uint32_t now,ManagerHttpPolicy policy){
		if(!channel || !generation || state_!=State::Idle || !policy.host || !policy.origin || !policy.csrf || policy.maxBody>Capacity){ return false; }
		channel_=channel; generation_=generation; started_=last_=now; policy_=policy; state_=State::Receiving; return true;
	}
	// 別接続の入力で既存の受信枠を上書きしない。異常要求の再同期は行わない。
	ManagerHttpResult append(std::uint64_t channel,std::uint32_t generation,std::uint32_t now,const char* bytes,std::size_t size){
		using R=ManagerHttpResult;
		if(!poll(generation,now) || !same(channel,generation)){ return R::Forbidden; }
		if(state_!=State::Receiving){ cancel(); return R::Invalid; }
		if(!bytes || !size){ cancel(); return R::Invalid; }
		if(size>Capacity-used_){ cancel(); return R::TooLarge; }
		const auto old=used_; std::memcpy(bytes_+used_,bytes,size); used_+=size;
		if(expected_ && used_<expected_){ return R::Incomplete; }
		if(!expected_){
			// ヘッダー終端まで増分探索し、本文待ちでヘッダーを再解析しない。
			std::size_t start=0; if(old>=3){ start=old-3; }
			bool complete=false;
			for(std::size_t i=start;i+4<=used_;++i){ if(std::memcmp(bytes_+i,"\r\n\r\n",4)==0){ complete=true; break; } }
			if(!complete){ if(used_>=4096 || used_==Capacity){ cancel(); return R::TooLarge; } return R::Incomplete; }
		}
		const auto result=ManagerHttp::inspect(bytes_,used_,policy_,request_,&expected_);
		if(result==R::Ok){ state_=State::Ready; }
		else if(result!=R::Incomplete){ cancel(); }
		else if(!expected_ || expected_>Capacity || used_==Capacity){ cancel(); return R::TooLarge; }
		return result;
	}
	// 取得は一度だけ。返したviewはrelease/finish/cancelまで有効で、別実行文脈に渡さない。
	bool take(std::uint64_t channel,std::uint32_t generation,std::uint32_t now,ManagerHttpRequest& out){
		out={};
		if(!poll(generation,now) || !same(channel,generation) || state_!=State::Ready){ return false; }
		out=request_; state_=State::Taken; return true;
	}
	// API処理が終わったら受信内容だけを消去する。応答配送の接続番号と期限は維持する。
	bool release(std::uint64_t channel,std::uint32_t generation){
		if(!same(channel,generation) || state_!=State::Taken){ return false; }
		wipeRequest(); state_=State::Consumed; return true;
	}
	bool finish(std::uint64_t channel){ if(!channel || channel!=channel_){ return false; } cancel(); return true; }
};
}

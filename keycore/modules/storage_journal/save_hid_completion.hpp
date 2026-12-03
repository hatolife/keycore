#pragma once
#include <cstddef>
#include <cstdint>
namespace keycore {
// 保存HIDとUSB転送完了証拠を関連付ける。物理Flashの排他・最終判定・実行は行わない。
template<class Feature,class Completion> class SaveHidCompletion {
	Feature& feature_;
	Completion& completion_;
	const std::uint32_t board_;
	std::uint32_t session_=0, receipt_=0;
public:
	SaveHidCompletion(Feature& feature,Completion& completion,std::uint32_t board):feature_(feature),completion_(completion),board_(board){}
	SaveHidCompletion(const SaveHidCompletion&)=delete;
	SaveHidCompletion& operator=(const SaveHidCompletion&)=delete;
	void reset(){ receipt_=0; feature_.reset(); }
	void poll(std::uint32_t session,std::uint32_t now,bool allowed,bool idle){ feature_.tick(session,now,allowed,idle,false); }
	bool set(const std::uint8_t* data,std::size_t size,std::uint32_t session,std::uint32_t now,bool allowed,bool idle){
		receipt_=0; return feature_.set(data,size,session,now,allowed,idle);
	}
	std::size_t get(std::uint8_t interfaceNumber,std::uint8_t* data,std::size_t size,std::uint32_t session){
		receipt_=0;
		const auto n=feature_.get(data,size,session);
		const auto token=feature_.pendingReceipt(session);
		if(n && token && completion_.response(interfaceNumber,data,n,board_,token)){ session_=session; receipt_=token; }
		return n;
	}
	// 外側タスクからのみ呼ぶ。trueはUSB完了証拠の消費であり、Flash書込み許可そのものではない。
	bool take(std::uint32_t session,std::uint32_t now,bool allowed,bool idle,bool transportIdle){
		poll(session,now,allowed,idle);
		const auto token=feature_.pendingReceipt(session);
		if(!token || session!=session_ || token!=receipt_){ receipt_=0; return false; }
		if(!transportIdle || !allowed || !idle || !completion_.consume(board_,token)){ return false; }
		receipt_=0; return true;
	}
	// 分割保存の各段階で新しいUSB完了証拠を消費し、終了時には必ず失効させる。
	template<class Guard> bool executeChecked(std::uint32_t session,std::uint32_t now,bool allowed,bool idle,bool transportIdle,Guard guard){
		if(!take(session,now,allowed,idle,transportIdle)){ return false; }
		struct Revoke { Completion& completion; ~Revoke(){ completion.revoke(); } } revoke{completion_};
		const auto token=feature_.pendingReceipt(session);
		feature_.tickChecked(session,now,allowed,idle,[&](){ return token && feature_.pendingReceipt(session)==token && completion_.permitted(board_,token) && guard(token) && completion_.permitted(board_,token); });
		return true;
	}
};
}

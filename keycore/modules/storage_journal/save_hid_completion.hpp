#pragma once
#include <save_transfer_gate.hpp>
namespace keycore {
// 保存HIDとUSB転送完了証拠を関連付ける。物理Flashの排他・最終判定・実行は行わない。
template<class Feature,class Completion> class SaveHidCompletion {
	Feature& feature_;
	SaveTransferGate<Completion> gate_;
public:
	SaveHidCompletion(Feature& feature,Completion& completion,std::uint32_t board):feature_(feature),gate_(completion,board){}
	SaveHidCompletion(const SaveHidCompletion&)=delete;
	SaveHidCompletion& operator=(const SaveHidCompletion&)=delete;
	void reset(){ gate_.reset(); feature_.reset(); }
	void poll(std::uint32_t session,std::uint32_t now,bool allowed,bool idle){ feature_.tick(session,now,allowed,idle,false); }
	bool set(const std::uint8_t* data,std::size_t size,std::uint32_t session,std::uint32_t now,bool allowed,bool idle){
		gate_.reset(); return feature_.set(data,size,session,now,allowed,idle);
	}
	std::size_t get(std::uint8_t interfaceNumber,std::uint8_t* data,std::size_t size,std::uint32_t session){
		const auto n=feature_.get(data,size,session);
		gate_.response(interfaceNumber,data,n,session,feature_.pendingReceipt(session)); return n;
	}
	// 外側タスクからのみ呼ぶ。trueはUSB完了証拠の消費であり、Flash書込み許可そのものではない。
	bool take(std::uint32_t session,std::uint32_t now,bool allowed,bool idle,bool transportIdle){
		poll(session,now,allowed,idle);
		return gate_.take(session,feature_.pendingReceipt(session),transportIdle && allowed && idle);
	}
	// 分割保存の各段階で新しいUSB完了証拠を消費し、終了時には必ず失効させる。
	template<class Guard> bool executeChecked(std::uint32_t session,std::uint32_t now,bool allowed,bool idle,bool transportIdle,Guard guard){
		poll(session,now,allowed,idle);
		return gate_.executeChecked(session,feature_.pendingReceipt(session),transportIdle && allowed && idle,[&](){ return feature_.pendingReceipt(session); },guard,[&](auto checked){ feature_.tickChecked(session,now,allowed,idle,checked); });
	}
};
}

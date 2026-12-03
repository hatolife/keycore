#pragma once
#include <cstddef>
#include <cstdint>
namespace keycore {
// 応答済み保存予約とUSB転送完了証拠を関連付ける。物理許可・Flash操作は呼出し側の責務とする。
template<class Completion> class SaveTransferGate {
	Completion& completion_;
	const std::uint32_t board_;
	std::uint32_t session_=0, receipt_=0;
public:
	SaveTransferGate(Completion& completion,std::uint32_t board):completion_(completion),board_(board){}
	SaveTransferGate(const SaveTransferGate&)=delete;
	SaveTransferGate& operator=(const SaveTransferGate&)=delete;
	void reset(){ receipt_=0; completion_.revoke(); }
	bool response(std::uint8_t interfaceNumber,const std::uint8_t* data,std::size_t size,std::uint32_t session,std::uint32_t token){
		reset();
		if(!token || !size || !completion_.response(interfaceNumber,data,size,board_,token)){ return false; }
		session_=session; receipt_=token; return true;
	}
	// 一時的な証拠不足では消費しない。予約や接続が変わった場合は失効させる。
	bool take(std::uint32_t session,std::uint32_t token,bool ready){
		if(!token || session!=session_ || token!=receipt_){ reset(); return false; }
		if(!ready || !completion_.consume(board_,token)){ return false; }
		receipt_=0; return true;
	}
	// 各分割段階で新しい転送完了証拠を要求し、終了時には必ず失効させる。
	// currentTokenとguardはFlash排他取得後やIRQ停止中にも安全に呼べること。
	template<class CurrentToken,class Guard,class Step> bool executeChecked(std::uint32_t session,std::uint32_t token,bool ready,CurrentToken currentToken,Guard guard,Step step){
		if(!take(session,token,ready)){ return false; }
		struct Revoke { Completion& completion; ~Revoke(){ completion.revoke(); } } revoke{completion_};
		step([&](){ return currentToken()==token && completion_.permitted(board_,token) && guard(token) && currentToken()==token && completion_.permitted(board_,token); });
		return true;
	}
};
}

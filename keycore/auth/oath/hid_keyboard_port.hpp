#pragma once
#include "hid_output.hpp"
namespace keycore {
// BackendはUSB接続世代、プロトコル、通常キューの空き、実転送ticketを提供する。
// submitは期待USB世代・プロトコルの下でバイト列を同期コピーし、0は未受付を表す。completionは同じticketの転送完了を返す。
// 通常レポートの送信側はblocked()を確認し、trueの間は送信しない。pollDrainは周期的に呼ぶ。
template<bool Nkro,class Backend> class OathKeyboardPort {
	Backend& backend_;
	std::uint64_t session_=0,ticket_=0;
	std::uint8_t protocol_=0,sentProtocol_=0;
	bool active_=false,draining_=false,neutral_=true,sentNeutral_=false;
	bool sameSession() const{ return session_ && backend_.session()==session_; }
	void clear(){ session_=ticket_=0; protocol_=sentProtocol_=0; active_=draining_=false; neutral_=true; sentNeutral_=false; }
	// USB世代の変更後も、未確認の押下を残した可能性があれば全解放だけを要求する。
	void connectionLost(){
		if(!ticket_ && neutral_){ clear(); return; }
		session_=ticket_=0; active_=false; draining_=true; neutral_=sentNeutral_=false;
	}
	static bool validProtocol(std::uint8_t p){ return p<=1; }
	std::uint64_t send(std::uint8_t usage){
		const auto protocol=backend_.protocol();
		if(!validProtocol(protocol) || !sameSession() || !backend_.ready() || ticket_){ return 0; }
		std::array<std::uint8_t,29> report{}; std::size_t size=8;
		if(Nkro && protocol==1){ size=report.size(); if(usage){ report[1+usage/8]=static_cast<std::uint8_t>(1u<<(usage%8)); } }
		else{ report[2]=usage; }
		const auto ticket=backend_.submit(session_,protocol,report.data(),size);
		volatile std::uint8_t* bytes=report.data(); for(std::size_t i=0;i<report.size();++i){ bytes[i]=0; }
		if(ticket){ ticket_=ticket; sentProtocol_=protocol; sentNeutral_=usage==0; neutral_=false; } return ticket;
	}
	OathHidCompletion pollTransfer(){
		const auto state=backend_.completion(ticket_);
		if(state!=OathHidCompletion::Pending){ neutral_=state==OathHidCompletion::Delivered && sentNeutral_ && sentProtocol_==backend_.protocol(); ticket_=0; }
		return state;
	}
public:
	explicit OathKeyboardPort(Backend& backend):backend_(backend){}
	OathKeyboardPort(const OathKeyboardPort&)=delete;
	OathKeyboardPort& operator=(const OathKeyboardPort&)=delete;
	bool blocked() const{ return active_ || draining_; }
	bool acquire(std::uint64_t session){
		if(blocked() || !session || backend_.session()!=session || !backend_.normalIdle() || !backend_.ready() || !validProtocol(backend_.protocol())){ return false; }
		session_=session; protocol_=sentProtocol_=backend_.protocol(); active_=true; neutral_=true; return true;
	}
	bool live(std::uint64_t session) const{ return active_ && session==session_ && sameSession() && backend_.protocol()==protocol_ && backend_.normalIdle(); }
	std::uint64_t submit(std::uint64_t session,std::uint8_t usage){
		if(!live(session) || (usage && (usage<0x1e || usage>0x27))){ return 0; } return send(usage);
	}
	OathHidCompletion completion(std::uint64_t session,std::uint64_t ticket){
		if(!live(session) || !ticket || ticket!=ticket_){ return OathHidCompletion::Failed; } return pollTransfer();
	}
	// 中断時に通常キーの排他を解除せず、残存転送の完了と全解放を待つ。
	void finish(std::uint64_t session,bool success){
		if(!active_ || session!=session_){ return; }
		active_=false;
		if(!sameSession()){ connectionLost(); return; }
		if(success && !ticket_ && neutral_ && protocol_==backend_.protocol()){ clear(); return; }
		draining_=true;
	}
	void pollDrain(){
		if(!draining_){ return; }
		if(!sameSession()){
			connectionLost(); if(!draining_){ return; }
			session_=backend_.session(); if(!session_){ return; }
		}
		if(ticket_ && pollTransfer()==OathHidCompletion::Pending){ return; }
		if(neutral_ && sentProtocol_==backend_.protocol() && backend_.ready()){ clear(); return; }
		// 解放レポート以外は再送しない。入力状態や許可が失効していても同じ接続を解放する。
		send(0);
	}
};
}

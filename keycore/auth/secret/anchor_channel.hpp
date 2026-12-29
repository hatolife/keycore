#pragma once
#include "anchor_wire.hpp"

namespace keycore {
namespace anchor_detail {
// Streamは同じ相互認証済み接続で固定長の全バイトを期限内に処理する。
// currentは証明書とscopeの対応、失効、接続・処理期限を確認し、一度の失敗で接続を捨てる。
template<class Stream> class Endpoint {
	using Step=AnchorStep;
	Stream& stream_;
	const AnchorScope scope_;
	AnchorId session_{};
	std::uint32_t sequence_=0;
	enum class State { Idle, Busy, Stopped };
	State state_=State::Idle;
protected:
	Endpoint(Stream& stream,const AnchorScope& scope):stream_(stream),scope_(scope){}
	Endpoint(const Endpoint&)=delete;
	Endpoint& operator=(const Endpoint&)=delete;
	bool live(){ return state_==State::Busy && stream_.current(scope_) && state_==State::Busy; }
	bool begin(){
		if(state_!=State::Idle){ return false; }
		state_=State::Busy; return true;
	}
	bool end(bool ok){
		state_=ok?State::Idle:State::Stopped;
		return ok;
	}
	bool accept(const AnchorRequest& r){
		if(!(r.scope==scope_) || r.sequence<=sequence_ || !live()){ return false; }
		if(!sequence_){
			if(r.operation!=AnchorOperation::Read || r.sequence!=1){ return false; }
			session_=r.session;
		}
		if(r.session!=session_){ return false; }
		sequence_=r.sequence;
		return true;
	}
	bool send(const AnchorMessage& m){
		AnchorFrame frame;
		return AnchorWire::encode(m,frame) && live() && stream_.send(frame) && live();
	}
	bool receive(AnchorMessage& m){
		AnchorFrame frame{};
		return live() && stream_.receive(frame) && live() && AnchorWire::decode(frame.data(),frame.size(),m);
	}
};
}

// 0092。途中切断時は結果不明。接続とIndependentAnchorを作り直して再読出しする。
template<class Stream> class AnchorChannel:private anchor_detail::Endpoint<Stream> {
	using Base=anchor_detail::Endpoint<Stream>;
	using Step=AnchorStep;
	template<class Guard> bool perform(const AnchorRequest& r,Guard guard,AnchorReceipt& out){
		if(!this->accept(r) || !this->send({Step::Request,{r},{}})){ return false; }
		AnchorMessage reply;
		if(!this->receive(reply) || !(reply.body.request==r)){ return false; }
		AnchorId challenge{};
		if(reply.step==Step::Challenge){
			challenge=reply.challenge;
			const bool approved=guard();
			if(!this->send({approved?Step::Permit:Step::Abort,{r},challenge}) ||
				!this->receive(reply) || !(reply.body.request==r) ||
				(!approved && reply.body.status!=AnchorStatus::Denied)){ return false; }
		}
		if(reply.step!=Step::Receipt || challenge!=reply.challenge || !this->live()){ return false; }
		out=reply.body;
		return true;
	}
public:
	AnchorChannel(Stream& stream,const AnchorScope& scope):Base(stream,scope){}
	bool read(AnchorRequest r,AnchorReceipt& out){
		out={};
		if(!this->begin()){ return false; }
		return this->end(r.operation==AnchorOperation::Read && perform(r,[](){ return false; },out));
	}
	template<class Guard> bool replace(AnchorRequest r,Guard guard,AnchorReceipt& out){
		out={};
		if(!this->begin()){ return false; }
		return this->end(r.operation==AnchorOperation::Replace && perform(r,guard,out));
	}
};

// 保存先側。Storageは比較交換の排他区間内で旧版の一致後、変更の直前にのみ確認を要求する。
// 許可応答を受理できなくても更新しない。途中の接続を別の処理へ再利用しない。
template<class Stream,class Storage,class Random> class AnchorEndpoint:private anchor_detail::Endpoint<Stream> {
	using Base=anchor_detail::Endpoint<Stream>;
	using Step=AnchorStep;
	Storage& storage_;
	Random& random_;
	bool serve(){
		AnchorMessage m;
		if(!this->receive(m) || m.step!=Step::Request || !this->accept(m.body.request)){ return false; }
		const AnchorRequest r=m.body.request;
		AnchorReceipt out;
		AnchorId ticket{};
		if(r.operation==AnchorOperation::Read){
			if(!storage_.read(r,out)){ return false; }
		}else{
			bool asked=false,answered=false,approved=false;
			auto authorize=[&](){
				if(asked){ answered=false; return false; }
				asked=true;
				if(!this->live() || !random_(ticket.data(),ticket.size()) || ticket==AnchorId{} ||
					!this->send({Step::Challenge,{r},ticket}) || !this->receive(m) ||
					!(r==m.body.request) || ticket!=m.challenge ||
					(m.step!=Step::Permit && m.step!=Step::Abort) || !this->live()){ return false; }
				answered=true;
				approved=m.step==Step::Permit;
				return approved;
			};
			if(!storage_.replace(r,authorize,out) || (asked && !answered) ||
				(out.status==AnchorStatus::Saved && !approved) ||
				(answered && !approved && out.status!=AnchorStatus::Denied)){ return false; }
		}
		return out.request==r && this->send({Step::Receipt,out,ticket});
	}
public:
	AnchorEndpoint(Stream& stream,Storage& storage,Random& random,const AnchorScope& scope)
		:Base(stream,scope),storage_(storage),random_(random){}
	bool once(){
		if(!this->begin()){ return false; }
		return this->end(serve());
	}
};
}

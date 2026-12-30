#pragma once
#include "tls_frame.hpp"
#include "../../auth/transport/manager_tls_mbedtls.hpp"

namespace keycore { namespace rp2350 {
struct TlsConnection {
	std::uint32_t channel=0,generation=0,started=0;
};
struct TlsObservation {
	std::uint32_t channel=0,generation=0,now=0;
	bool trusted=false,trustedTime=false;
};

// 1接続専用の非ブロッキングBIO。呼出しごとの送信先と、未読の暗号文だけを保持する。
class TlsRelayBio {
	using Byte=std::uint8_t;
	using Size=std::size_t;
	using Frame=TlsFrameCodec;
	std::array<Byte,Frame::Capacity> input_{};
	Size offset_=0,remaining_=0,written_=0;
	TlsFrame* out_=nullptr;
	bool waiting_=false;
public:
	bool start(const TlsFrame& in,Size n,TlsFrame& out){
		if(out_ || n>input_.size() || (n && remaining_)){ return false; }
		if(n){
			std::copy_n(in.data()+Frame::Header,n,input_.begin());
			offset_=0; remaining_=n;
		}
		out_=&out; written_=0; waiting_=false;
		return true;
	}
	void end(){ out_=nullptr; }
	bool empty() const{ return !remaining_; }
	bool waiting() const{ return waiting_; }
	Size written() const{ return written_; }
	static int send(void* self,const Byte* p,Size n){
		auto& b=*static_cast<TlsRelayBio*>(self);
		if(!b.out_ || !p || !n){ return MBEDTLS_ERR_SSL_BAD_INPUT_DATA; }
		const auto space=Frame::Capacity-b.written_;
		if(!space){ return MBEDTLS_ERR_SSL_WANT_WRITE; }
		n=std::min(n,space);
		std::copy_n(p,n,b.out_->begin()+Frame::Header+b.written_); b.written_+=n;
		return static_cast<int>(n);
	}
	static int receive(void* self,Byte* p,Size n){
		auto& b=*static_cast<TlsRelayBio*>(self);
		if(!b.out_ || !p || !n){ return MBEDTLS_ERR_SSL_BAD_INPUT_DATA; }
		if(!b.remaining_){ b.waiting_=true; return MBEDTLS_ERR_SSL_WANT_READ; }
		n=std::min(n,b.remaining_);
		std::copy_n(b.input_.begin()+b.offset_,n,p);
		b.offset_+=n; b.remaining_-=n;
		return static_cast<int>(n);
	}
};

// Secure側は接続ごとに新しいインスタンスを使う。監視元が全接続の排他・世代・失効を保持する。
// ネットワーク入力はTLSの暗号文だけ。1回の呼出しでTLSの1段階か、単一要求の処理を行う。
template<class Monitor,class Handler> class TlsRelay {
	using Frame=TlsFrameCodec;
	using Word=std::uint32_t;
	using Result=ManagerTlsResult;
	using Progress=TlsProgress;
	Monitor& monitor_;
	Handler& handler_;
	TlsConnection session_{};
	TlsRelayBio bio_;
	ManagerTlsMbedTls tls_;
	enum class State { New, Handshake, Application, Closed };
	State state_=State::New;
	bool busy_=false,revoked_=false,owned_=false,need_=true,trustedTime_=false;
	Word step_=0,age_=0;
	struct Lock {
		bool& flag;
		explicit Lock(bool& active):flag(active){ active=true; }
		~Lock(){ flag=false; }
	};
	bool current(){
		const auto s=monitor_.observe();
		const Word elapsed=s.now-session_.started;
		trustedTime_=s.trustedTime;
		if(!s.trusted || !trustedTime_ || s.channel!=session_.channel || s.generation!=session_.generation ||
			elapsed<age_ || elapsed>=30000){ revoked_=true; }
		age_=elapsed;
		return owned_ && !revoked_;
	}
	void close(){
		state_=State::Closed;
		if(owned_){
			bio_={}; tls_.close(); handler_.close();
			owned_=false; monitor_.release(session_);
		}
	}
	Progress advance(){
		auto valid=[&](){ return current(); };
		if(state_==State::Handshake){
			const auto rc=tls_.handshake();
			if(rc==Result::Ready){
				if(!current() || !handler_.begin(tls_,session_,valid)){ return Progress::Denied; }
				state_=State::Application;
			}else if(rc!=Result::Pending){ return Progress::Denied; }
		}else{
			if(!tls_.pairedCurrent()){ return Progress::Denied; }
			const auto rc=handler_.process(tls_,bio_,valid);
			if(rc==Result::Ready){
				// 送信許可の最終検査まで暗号文は保護側に留め、単一応答とclose_notifyを同じ枠で渡す。
				if(!bio_.empty() || !bio_.written() || !current() || !handler_.complete(tls_,valid) ||
					!current() || tls_.shutdown()!=Result::Closed){ return Progress::Denied; }
				return Progress::Complete;
			}
			if(rc!=Result::Pending || bio_.written()){ return Progress::Denied; }
		}
		return bio_.waiting()?Progress::Receive:Progress::Advance;
	}
public:
	TlsRelay(Monitor& monitor,Handler& handler):monitor_(monitor),handler_(handler){}
	~TlsRelay(){ cancel(); }
	TlsRelay(const TlsRelay&)=delete;
	TlsRelay& operator=(const TlsRelay&)=delete;
	bool closed() const{ return state_==State::Closed; }
	bool open(mbedtls_x509_crt& cert,mbedtls_pk_context& key,mbedtls_x509_crt& ca,
			mbedtls_f_rng_t* random,void* rng){
		if(busy_ || state_!=State::New){ cancel(); return false; }
		Lock lock(busy_);
		owned_=monitor_.claim(session_);
		if(!owned_ || !session_.generation || !session_.channel || !current() ||
			!tls_.startPaired(cert,key,ca,trustedTime_,random,rng,&bio_,TlsRelayBio::send,TlsRelayBio::receive) ||
			!current()){ close(); return false; }
		state_=State::Handshake; return true;
	}
	// 入力の停止中も保護側の監視処理から呼ぶ。再入時には実行中の結果を失効させる。
	bool poll(){
		if(busy_ || !owned_){ cancel(); return false; }
		Lock lock(busy_);
		if(!current() || (state_==State::Application &&
			(!tls_.pairedCurrent() || !handler_.current(tls_,[&](){ return current(); }))) || !current()){
			close(); return false;
		}
		return true;
	}
	void cancel(){
		if(busy_){ revoked_=true; return; }
		Lock lock(busy_);
		close();
	}
	// 呼出し元は入出力ともSecure専用の別々のバッファを渡す。失敗時は未配送分も全消去する。
	Progress step(const TlsFrame& in,TlsFrame& out){
		out={};
		if(busy_ || !owned_){ cancel(); return Progress::Denied; }
		Lock lock(busy_);
		std::size_t n=0;
		if(!current() || step_>=8192 || !Frame::valid(in,session_.channel,++step_,n) || in[3]!=1 ||
			(need_!=(n!=0)) || !bio_.start(in,n,out)){
			close(); return Progress::Denied;
		}
		const auto result=advance();
		bio_.end();
		const auto written=bio_.written();
		const bool ok=result!=Progress::Denied && current();
		if(!ok || result==Progress::Complete){ close(); }
		if(!ok || revoked_){ out={}; return Progress::Denied; }
		need_=result==Progress::Receive;
		Frame::tag(out,static_cast<std::uint8_t>(result),session_.channel,step_,written);
		return result;
	}
};
}}

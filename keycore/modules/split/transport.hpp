#pragma once
#include <protocol.hpp>
namespace keycore {
// 1フレームずつ送信し、FIFO投入完了と物理送信完了を区別する。
template<std::size_t N> class SplitTx {
	using Frame=SplitFrame<N>;
	typename Frame::Wire bytes_{};
	std::size_t sent_=0;
	bool active_=false;
public:
	bool active() const{ return active_; }
	bool start(const Frame& f){ if(active_){ return false; } bytes_=f.encode(); sent_=0; active_=true; return true; }
	// writeは1バイトの受理、drainedはシフトレジスタまでの送信完了を表す。
	template<class Write,class Drained> bool step(Write write,Drained drained,std::size_t budget){
		if(!active_){ return false; }
		while(sent_<bytes_.size() && budget){ if(!write(bytes_[sent_])){ return false; } ++sent_; --budget; }
		if(sent_!=bytes_.size() || !drained()){ return false; }
		active_=false; return true;
	}
	void abort(){ active_=false; sent_=0; }
};
// 半二重の電気的制御はドライバー側に任せ、応答は検証済みのPollからのみ生成する。
template<std::size_t N> class SplitSlavePort {
	using Frame=SplitFrame<N>;
	SplitReader<N> reader_;
	SplitTx<N> tx_;
	std::uint32_t since_=0, txTimeout_;
public:
	explicit SplitSlavePort(std::uint32_t txTimeout):txTimeout_(txTimeout){}
	bool transmitting() const{ return tx_.active(); }
	// v3の要求は設定を受理した走査側だけが応答できる。旧版は既定値を要求する。
	template<class Configure> bool receive(std::uint8_t byte,const typename Frame::Keys& keys,std::uint32_t now,bool rawReleased,Configure configure){
		if(tx_.active()){ return false; }
		Frame req; if(!reader_.push(byte,req) || req.kind!=SplitKind::Poll || !configure(req.debounceMs,now)){ return false; }
		Frame reply; reply.kind=SplitKind::State; reply.sequence=req.sequence; reply.keys=keys; reply.version=req.version; reply.rawReleased=req.version>=2 && rawReleased;
		for(bool down:keys){ if(down){ reply.rawReleased=false; break; } }
		since_=now; return tx_.start(reply);
	}
	bool receive(std::uint8_t byte,const typename Frame::Keys& keys,std::uint32_t now,bool rawReleased=false){ return receive(byte,keys,now,rawReleased,[](std::uint8_t ms,std::uint32_t){ return !ms; }); }
	template<class Write,class Drained> bool transmit(Write write,Drained drained,std::size_t budget){ return tx_.step(write,drained,budget); }
	bool tick(std::uint32_t now){ if(!tx_.active() || now-since_<txTimeout_){ return false; } reset(); return true; }
	void reset(){ reader_.reset(); tx_.abort(); }
};
// マスターは1要求ずつ発行し、物理送信中の受信データを解釈しない。
template<std::size_t N> class SplitMasterPort {
	using Frame=SplitFrame<N>;
	SplitMaster<N> master_;
	SplitReader<N> reader_;
	SplitTx<N> tx_;
	std::uint32_t since_=0, txTimeout_;
public:
	SplitMasterPort(std::size_t offset,std::uint32_t txTimeout,std::uint32_t replyTimeout,std::uint32_t linkTimeout,std::uint32_t initialSequence=0,bool requestRawRelease=false,bool cancelReleased=false):master_(offset,replyTimeout,linkTimeout,initialSequence,requestRawRelease,cancelReleased),txTimeout_(txTimeout){}
	bool transmitting() const{ return tx_.active(); }
	bool remoteReleased(std::uint32_t now) const{ return !tx_.active() && master_.remoteReleased(now); }
	bool remoteRawReleased(std::uint32_t now) const{ return !tx_.active() && master_.remoteRawReleased(now); }
	bool remoteRawActive(std::uint32_t now) const{ return master_.remoteRawActive(now); }
	SplitReleaseState remoteRawState(std::uint32_t now) const{ if(tx_.active() && now-since_>=txTimeout_){ return SplitReleaseState::Unavailable; } return master_.remoteRawState(now); }
	void reset(){ tx_.abort(); reader_.reset(); master_.cancelPoll(); }
	bool poll(std::uint32_t now,std::uint8_t debounceMs=0){
		if(tx_.active()){ return false; }
		Frame req; if(!master_.poll(now,req,debounceMs)){ return false; }
		reader_.reset(); since_=now; return tx_.start(req);
	}
	template<class Write,class Drained> bool transmit(Write write,Drained drained,std::size_t budget){ return tx_.step(write,drained,budget); }
	// trueの場合、ドライバーは送信FIFOとシフトレジスタを停止し受信へ戻す必要がある。
	template<class Emit> bool tick(std::uint32_t now,Emit emit){
		master_.tick(now,emit);
		if(!tx_.active() || now-since_<txTimeout_){ return false; }
		tx_.abort(); reader_.reset(); master_.cancelPoll(); return true;
	}
	template<class Emit> bool receive(std::uint8_t byte,std::uint32_t now,Emit emit){
		master_.receiveByte();
		if(tx_.active()){ master_.invalidateSnapshot(); return false; }
		Frame f; bool invalid=false;
		if(!reader_.push(byte,f,&invalid)){ if(invalid){ master_.invalidateSnapshot(); } return false; } return master_.receive(f,now,emit);
	}
};
}

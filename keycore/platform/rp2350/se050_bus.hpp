#pragma once
#include "../../auth/secret/secret_buffer.hpp"
#include <cstdint>
#include <cstddef>

namespace keycore {
// FG16専用。T=1の下位層であり、認証済みのWireや公開APIとしては使わない。
// 呼出しは保護された単一所有者からだけ許す。セッション番号は再起動をまたがない。
template<class Port> class Se050Bus {
	Port& port_;
	std::uint32_t generation_=0;
	bool enabled_=false,busy_=false;
	struct Guard {
		bool& flag;
		explicit Guard(bool& active):flag(active){ flag=true; }
		~Guard(){ flag=false; }
	};
	// 時計停止時も有限回で返す。32 bitのマイクロ秒時計の周回を許す。
	class Limit {
		Port& port_;
		const std::uint32_t start_;
		std::uint32_t last_,polls_=0;
	public:
		explicit Limit(Port& port):port_(port),start_(port.us()),last_(start_){}
		bool step(){
			const auto now=port_.us();
			if(++polls_>MaxPolls || now-last_>=TimeoutUs || now-start_>=TimeoutUs){ return false; }
			last_=now; return true;
		}
		bool wait(std::uint32_t delay){
			auto begin=last_;
			while(step()){ if(last_-begin>=delay){ return true; } }
			return false;
		}
	};
	bool stop(){
		enabled_=false;
		port_.isolate();
		return false;
	}
	bool transfer(std::uint32_t session,const std::uint8_t* tx,std::uint8_t* rx,std::size_t size){
		if(!current(session) || busy_){ return false; }
		Guard g(busy_);
		Limit time(port_);
		if(!size || size>MaxBytes || ((tx==nullptr)==(rx==nullptr)) || !port_.configured() || !port_.idle() ||
			!port_.linesHigh() || port_.fault() || port_.stopped() || port_.available()){ return stop(); }
		std::size_t sent=0,received=0;
		while(time.step()){
			if(!port_.configured() || port_.fault()){ return stop(); }
			if(port_.available()){
				if(!rx || received>=sent){ return stop(); }
				rx[received++]=port_.read();
				continue;
			}
			if(port_.stopped()){
				if(sent!=size){ return stop(); }
				if(!port_.idle()){ continue; }
				if(rx && received!=size){ continue; }
				port_.acknowledgeStop();
				// 確定前に遅れて届くエラー、過剰なデータ、期限切れも拒否する。
				if(!time.wait(5) || port_.fault() || port_.available() || !port_.idle() ||
					port_.stopped() || !port_.linesHigh() || !port_.configured() || !time.step()){ return stop(); }
				return true;
			}
			// 16段FIFOの半分を上限とし、受信未回収のReadを積み過ぎない。
			if(sent<size && (!rx || sent-received<8) && port_.writable()){
				port_.command(rx!=nullptr,tx?tx[sent]:0,sent+1==size);
				++sent;
			}
		}
		return stop();
	}
public:
	static constexpr std::size_t MaxBytes=260;
	static constexpr std::uint32_t TimeoutUs=100000,MaxPolls=2000000;
	using Buffer=SecretBuffer<MaxBytes>;
	explicit Se050Bus(Port& port):port_(port){}
	Se050Bus(const Se050Bus&)=delete;
	Se050Bus& operator=(const Se050Bus&)=delete;
	bool current(std::uint32_t session) const{ return port_.owner() && enabled_ && session==generation_; }

	// 失敗後に通信を自動再開しない。未確定操作の照合は上位層に任せる。
	std::uint32_t powerCycle(){
		if(!port_.owner() || busy_ || enabled_ || generation_==UINT32_MAX){ return 0; }
		Guard g(busy_);
		Limit time(port_);
		port_.isolate();
		port_.powerDown();
		if(!time.wait(2000) || port_.powered() || !port_.linesHigh()){ stop(); return 0; }
		port_.releaseEnable();
		if(!time.wait(20000) || !port_.powered() || !port_.linesHigh()){ stop(); return 0; }
		port_.releaseReset();
		while(!port_.resetDone()){ if(!time.step()){ stop(); return 0; } }
		if(!port_.configure()){ stop(); return 0; }
		while(!port_.active()){ if(!time.step()){ stop(); return 0; } }
		if(!time.step() || !port_.configured() || port_.fault() || port_.available() ||
			port_.stopped() || !port_.idle() || !port_.linesHigh()){ stop(); return 0; }
		enabled_=true;
		return ++generation_;
	}
	void close(std::uint32_t session){ if(current(session) && !busy_){ stop(); } }
	bool send(std::uint32_t session,const std::uint8_t* tx,std::size_t size){
		return transfer(session,tx,nullptr,size);
	}
	bool receive(std::uint32_t session,Buffer& buffer,std::size_t size){
		buffer.clear();
		if(transfer(session,nullptr,buffer.data(),size)){ return true; }
		buffer.clear(); return false;
	}
};
}

#pragma once
#include <cstdint>
namespace keycore {
// 収集は明示操作で開始し、終了後も安定解放まで通常入力を停止する。
template<class Collector> class EntropyCaptureMode {
public:
	enum class State { Idle, Collecting, Releasing };
private:
	Collector& collector_;
	State state_=State::Idle;
	std::uint64_t start_=0,last_=0,releasedAt_=0;
	std::uint32_t session_=0;
	bool released_=false;
	void release(){ collector_.cancel(); state_=State::Releasing; released_=false; }
public:
	static constexpr std::uint64_t timeoutUs=30000000, releaseUs=20000;
	static constexpr unsigned minIntervals=8, maxIntervals=128;
	explicit EntropyCaptureMode(Collector& collector):collector_(collector){}
	EntropyCaptureMode(const EntropyCaptureMode&)=delete;
	EntropyCaptureMode& operator=(const EntropyCaptureMode&)=delete;
	State state() const{ return state_; }
	bool blocked() const{ return state_!=State::Idle; }
	// eligibleは通信世代・認証/設定排他、quietは全キー解放と送信済み空レポートの証拠とする。
	bool begin(std::uint64_t now,std::uint32_t session,bool eligible,bool quiet){
		if(blocked() || !session || !eligible || !quiet || !collector_.start()){ return false; }
		start_=last_=now; session_=session; state_=State::Collecting; return true;
	}
	void cancel(){ if(state_==State::Collecting){ release(); } }
	// 各走査の前に呼ぶ。切断や認証開始時も押下中のキーを通常経路へ戻さない。
	void poll(std::uint64_t now,std::uint32_t session,bool eligible,bool allReleased){
		if(state_==State::Idle){ return; }
		if(now<last_){ release(); last_=now; return; }
		last_=now;
		if(state_==State::Collecting && (!eligible || session!=session_ || now-start_>=timeoutUs)){ release(); }
		if(state_!=State::Releasing){ return; }
		// 接続世代が変わった場合は以前の解放時間を引き継がない。
		if(session!=session_){ session_=session; released_=false; }
		if(!session || !eligible || !allReleased){ released_=false; return; }
		if(!released_){ released_=true; releasedAt_=now; return; }
		if(now-releasedAt_>=releaseUs){ state_=State::Idle; released_=false; }
	}
	// ローカル物理スキャンのエッジからだけ呼ぶ。遠隔入力とマクロは混合しない。
	void localEdge(std::uint64_t now){
		if(state_!=State::Collecting){ return; }
		if(now<last_){ release(); return; }
		last_=now;
		if(now-start_>=timeoutUs){ release(); return; }
		if(collector_.intervals()<maxIntervals){ collector_.physicalEdge(now); }
		if(!collector_.active()){ release(); }
	}
	template<class Sink> bool finish(std::uint64_t now,std::uint32_t session,bool eligible,Sink sink){
		if(state_!=State::Collecting){ return false; }
		if(now<last_){ release(); return false; }
		last_=now;
		if(!eligible || session!=session_ || now-start_>=timeoutUs || collector_.intervals()<minIntervals){ release(); return false; }
		const bool ok=collector_.finish(sink); release(); return ok;
	}
};
}

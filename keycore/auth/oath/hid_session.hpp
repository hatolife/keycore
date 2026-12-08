#pragma once
#include "hid_delivery.hpp"
namespace keycore {
// 取得時の共有書込み排他から配送時の共有読取り排他へ引き継ぐ。単一実行文脈専用。
// startとsealの間に別の操作・USBタスクを実行しない。seal前に数字を送信しない。
template<class Port,class Coordinator> class OathHidSession {
	Coordinator& coordinator_;
	OathHidDelivery<Port> delivery_;
	std::uint64_t lock_=0;
	bool fault_=false;
	bool release(){
		if(!lock_){ return true; }
		const auto lock=lock_; lock_=0;
		if(!coordinator_.finishRead(lock)){ fault_=true; return false; } return true;
	}
public:
	OathHidSession(Port& port,Coordinator& coordinator):coordinator_(coordinator),delivery_(port){}
	OathHidSession(const OathHidSession&)=delete;
	OathHidSession& operator=(const OathHidSession&)=delete;
	~OathHidSession(){ cancel(); }
	bool usesCoordinator(const Coordinator& coordinator) const{ return &coordinator_==&coordinator; }
	bool blocked() const{ return fault_ || lock_ || delivery_.blocked(); }
	void cancel(){ delivery_.cancel(); release(); }
	// 書込み排他内で予約だけを作成する。取得制御と保存完了は上位層で保証する。
	template<class Live,class Current> bool start(const OathHidScope& scope,std::uint64_t now,const std::uint8_t* digits,std::size_t count,std::uint16_t period,std::uint64_t counter,Live live,Current current){
		if(blocked() || !coordinator_.writeActive()){ return false; }
		return delivery_.start(scope,now,digits,count,period,counter,live,current);
	}
	// 書込み終了と同じ同期処理内で呼ぶ。排他の引継ぎに失敗した場合は配送を取り消す。
	bool seal(std::uint32_t now){
		if(lock_ || fault_ || delivery_.result()!=OathHidResult::Pending){ return false; }
		lock_=coordinator_.beginRead(now); if(!lock_){ cancel(); return false; } return true;
	}
	template<class Live,class Current,class CanPress> OathHidResult tick(std::uint64_t now,Live live,Current current,CanPress canPress){
		if(!lock_ && delivery_.result()==OathHidResult::Pending){ delivery_.cancel(); }
		const auto result=delivery_.tick(now,live,current,canPress);
		if(result!=OathHidResult::Pending && !release()){ return OathHidResult::Aborted; } return result;
	}
	template<class Live,class Current> OathHidResult tick(std::uint64_t now,Live live,Current current){ return tick(now,live,current,[](){ return true; }); }
};
}

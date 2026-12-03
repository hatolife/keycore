#pragma once
#include <tap_dance_image.hpp>
#include <keymap_transaction.hpp>
namespace keycore {
// 可変長KCTDを固定容量の受信領域に保持し、同一接続・許可・停止状態でのみ一括反映する。
template<std::size_t Capacity> class DanceTransaction {
	static_assert(Capacity>0,"invalid dance capacity");
	const DynamicKeymap& map_;
	const std::uint32_t board_, timeout_;
	std::array<std::uint8_t,16+DanceRecordSize*Capacity> staged_{};
	std::size_t size_=0, received_=0;
	std::uint32_t session_=0, started_=0;
	TransactionResult stop(TransactionResult result){ abort(); return result; }
	TransactionResult check(std::uint32_t session,std::uint32_t now,bool allowed,bool idle){
		if(!active()){ return TransactionResult::Inactive; }
		if(!allowed || session!=session_){ return stop(TransactionResult::Denied); }
		if(now-started_>=timeout_){ return stop(TransactionResult::Expired); }
		if(!idle){ return stop(TransactionResult::Busy); }
		return TransactionResult::Ok;
	}
public:
	DanceTransaction(const DynamicKeymap& map,std::uint32_t board,std::uint32_t timeout):map_(map),board_(board),timeout_(timeout){}
	DanceTransaction(const DanceTransaction&)=delete;
	DanceTransaction& operator=(const DanceTransaction&)=delete;
	bool active() const{ return size_!=0; }
	bool readyToCommit() const{ std::size_t count=0; return active() && received_==size_ && validateDanceImage(map_,board_,staged_.data(),size_,Capacity,count); }
	std::size_t imageSize() const{ return size_; }
	void abort(){ size_=received_=0; }
	TransactionResult tick(std::uint32_t session,std::uint32_t now,bool allowed,bool idle){ return check(session,now,allowed,idle); }
	TransactionResult begin(std::uint32_t board,std::size_t size,std::uint32_t session,std::uint32_t now,bool allowed,bool idle){
		if(active()){ return TransactionResult::Busy; }
		if(!allowed){ return TransactionResult::Denied; }
		if(!idle){ return TransactionResult::Busy; }
		if(!board_ || board!=board_ || !timeout_ || timeout_>=0x80000000u || size<16 || size>staged_.size() || (size-16)%DanceRecordSize || size!=danceImageSize(map_,(size-16)/DanceRecordSize)){ return TransactionResult::Invalid; }
		size_=size; received_=0; session_=session; started_=now; return TransactionResult::Ok;
	}
	TransactionResult append(std::size_t offset,const std::uint8_t* data,std::size_t n,std::uint32_t session,std::uint32_t now,bool allowed,bool idle){
		const auto result=check(session,now,allowed,idle); if(result!=TransactionResult::Ok){ return result; }
		if(!data || !n || offset!=received_ || n>size_-received_){ return stop(TransactionResult::Invalid); }
		std::copy_n(data,n,staged_.begin()+received_); received_+=n; return TransactionResult::Ok;
	}
	// Applyは信頼済みの設定表に対する全件検証付き反映処理とし、通信処理と同じ文脈で実行する。
	template<class Apply> TransactionResult commit(std::uint32_t session,std::uint32_t now,bool allowed,bool idle,Apply apply){
		const auto result=check(session,now,allowed,idle); if(result!=TransactionResult::Ok){ return result; }
		if(received_!=size_ || !apply(staged_.data(),size_)){ return stop(TransactionResult::Invalid); }
		return stop(TransactionResult::Ok);
	}
};
}

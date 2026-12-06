#pragma once
#include <keymap_transaction.hpp>
namespace keycore {
// KCKMとKCTDを一体の不変候補として受信し、全検証後に単回適用する。Flashは変更しない。
// Runtimeは同一実行文脈のcapture/valid/matchesCaptured/applyを提供する。
template<class Runtime> class HistoryConfigurationTransaction {
	using Image=typename Runtime::Image;
	Runtime& runtime_;
	const std::uint32_t board_,timeout_;
	Image baseline_{},staged_{};
	std::size_t received_=0;
	std::uint32_t session_=0,started_=0;
	bool active_=false;
	TransactionResult stop(TransactionResult result){ abort(); return result; }
	TransactionResult check(std::uint32_t session,std::uint32_t now,bool allowed,bool idle){
		if(!active_){ return TransactionResult::Inactive; }
		if(!allowed || !session || session!=session_){ return stop(TransactionResult::Denied); }
		if(now-started_>=timeout_){ return stop(TransactionResult::Expired); }
		if(!idle){ return stop(TransactionResult::Busy); }
		return TransactionResult::Ok;
	}
public:
	HistoryConfigurationTransaction(Runtime& runtime,std::uint32_t board,std::uint32_t timeout):runtime_(runtime),board_(board),timeout_(timeout){}
	HistoryConfigurationTransaction(const HistoryConfigurationTransaction&)=delete;
	HistoryConfigurationTransaction& operator=(const HistoryConfigurationTransaction&)=delete;
	static constexpr std::size_t imageSize(){ return std::tuple_size<Image>::value; }
	bool active() const{ return active_; }
	// 編集開始時の画像と予約時の現用画像の一致を確認する。
	bool matchesBaseline(const std::uint8_t* data,std::size_t size) const{ return active_ && data && size==imageSize() && std::equal(baseline_.begin(),baseline_.end(),data); }
	// 予約中は基準画像を書き換えない。未予約時の読取りに既存領域を再利用する。
	bool read(typename Runtime::Legacy& scratch,std::uint8_t* out,std::size_t capacity){
		if(active_ || !out || capacity<imageSize() || !runtime_.capture(scratch,baseline_) || !runtime_.valid(baseline_)){ return false; }
		std::copy(baseline_.begin(),baseline_.end(),out); return true;
	}
	void abort(){ active_=false; received_=0; }
	// capture用の作業領域は呼出し側で確保・再利用する。受信中に別の設定操作を実行しないこと。
	TransactionResult begin(std::uint32_t board,std::size_t size,std::uint32_t session,std::uint32_t now,bool allowed,bool idle,typename Runtime::Legacy& scratch){
		if(active_){ return TransactionResult::Busy; }
		if(!allowed || !session){ return TransactionResult::Denied; }
		if(!idle){ return TransactionResult::Busy; }
		if(!board_ || board!=board_ || size!=imageSize() || !timeout_ || timeout_>=0x80000000u || !runtime_.capture(scratch,baseline_) || !runtime_.valid(baseline_)){ return TransactionResult::Invalid; }
		session_=session; started_=now; received_=0; active_=true; return TransactionResult::Ok;
	}
	TransactionResult tick(std::uint32_t session,std::uint32_t now,bool allowed,bool idle){ return check(session,now,allowed,idle); }
	TransactionResult append(std::size_t offset,const std::uint8_t* data,std::size_t size,std::uint32_t session,std::uint32_t now,bool allowed,bool idle){
		const auto result=check(session,now,allowed,idle); if(result!=TransactionResult::Ok){ return result; }
		if(!data || !size || offset!=received_ || size>imageSize()-received_){ return stop(TransactionResult::Invalid); }
		std::copy_n(data,size,staged_.begin()+received_); received_+=size; return TransactionResult::Ok;
	}
	// 承認候補と確定時の基準画像は同じ受信期間に固定する。
	bool readyToCommit() const{ return active_ && received_==imageSize() && runtime_.valid(staged_) && runtime_.matchesCaptured(baseline_); }
	TransactionResult commit(std::uint32_t session,std::uint32_t now,bool allowed,bool idle){
		const auto result=check(session,now,allowed,idle); if(result!=TransactionResult::Ok){ return result; }
		if(received_!=imageSize() || !runtime_.valid(staged_)){ return stop(TransactionResult::Invalid); }
		if(!runtime_.matchesCaptured(baseline_)){ return stop(TransactionResult::Conflict); }
		if(!runtime_.apply(staged_,now,allowed,idle)){ return stop(TransactionResult::Busy); }
		return stop(TransactionResult::Ok);
	}
};
}

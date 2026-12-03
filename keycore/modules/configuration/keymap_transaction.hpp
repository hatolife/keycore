#pragma once
#include <keymap_image.hpp>
#include <algorithm>
namespace keycore {
enum class TransactionResult { Ok, Busy, Denied, Invalid, Expired, Conflict, Inactive };
// RAM上に全設定を受信し、検証と権限確認を終えてから一括適用する。
// 単一の実行文脈で使用し、sessionはホスト要求ではなくボード側の接続世代を渡す。
template<std::size_t Actions> class KeymapTransaction {
	static_assert(Actions>0,"invalid keymap geometry");
	static constexpr std::size_t Size=16+4*Actions;
	using Image=std::array<std::uint8_t,Size>;
	DynamicKeymap& map_;
	const std::uint32_t board_, timeout_;
	Image baseline_{}, staged_{};
	std::uint32_t session_=0, started_=0;
	std::size_t received_=0;
	bool active_=false;
	TransactionResult stop(TransactionResult result){ abort(); return result; }
	TransactionResult check(std::uint32_t session,std::uint32_t now,bool allowed,bool idle){
		if(!active_){ return TransactionResult::Inactive; }
		if(!allowed || session!=session_){ return stop(TransactionResult::Denied); }
		if(now-started_>=timeout_){ return stop(TransactionResult::Expired); }
		if(!idle){ return stop(TransactionResult::Busy); }
		return TransactionResult::Ok;
	}
	bool unchanged() const{
		if(keymapImageSize(map_)!=Size){ return false; }
		for(std::size_t l=0;l<map_.layers();++l){ for(std::size_t k=0;k<map_.keys();++k){ Action a{}; std::uint8_t bytes[4]; if(!map_.get(l,k,a) || !map_.validAction(a)){ return false; } encodeAction(bytes,a); if(!std::equal(bytes,bytes+4,baseline_.data()+12+4*(l*map_.keys()+k))){ return false; } } }
		return true;
	}
public:
	KeymapTransaction(DynamicKeymap& map,std::uint32_t board,std::uint32_t timeout):map_(map),board_(board),timeout_(timeout){}
	KeymapTransaction(const KeymapTransaction&)=delete;
	KeymapTransaction& operator=(const KeymapTransaction&)=delete;
	static constexpr std::size_t imageSize(){ return Size; }
	bool active() const{ return active_; }
	bool readyToCommit() const{ return active_ && received_==Size && unchanged() && validateKeymapImage(map_,board_,staged_.data(),Size); }
	void abort(){ active_=false; received_=0; }
	// 切断、権限失効、入力再開、期限切れを通常タスクからも通知する。
	TransactionResult tick(std::uint32_t session,std::uint32_t now,bool allowed,bool idle){ return check(session,now,allowed,idle); }
	TransactionResult begin(std::uint32_t board,std::size_t size,std::uint32_t session,std::uint32_t now,bool allowed,bool idle){
		if(active_){ return TransactionResult::Busy; }
		if(!allowed){ return TransactionResult::Denied; }
		if(!idle){ return TransactionResult::Busy; }
		if(!board_ || board!=board_ || size!=Size || !timeout_ || timeout_>=0x80000000u || !saveKeymap(map_,board_,baseline_.data(),Size)){ return TransactionResult::Invalid; }
		session_=session; started_=now; received_=0; active_=true; return TransactionResult::Ok;
	}
	// オフセットが連続する受信だけを許可し、不正な要求はトランザクション全体を破棄する。
	TransactionResult append(std::size_t offset,const std::uint8_t* bytes,std::size_t n,std::uint32_t session,std::uint32_t now,bool allowed,bool idle){
		const auto result=check(session,now,allowed,idle); if(result!=TransactionResult::Ok){ return result; }
		if(!bytes || !n || offset!=received_ || n>Size-received_){ return stop(TransactionResult::Invalid); }
		std::copy_n(bytes,n,staged_.begin()+received_); received_+=n; return TransactionResult::Ok;
	}
	TransactionResult commit(std::uint32_t session,std::uint32_t now,bool allowed,bool idle){
		const auto result=check(session,now,allowed,idle); if(result!=TransactionResult::Ok){ return result; }
		if(received_!=Size){ return stop(TransactionResult::Invalid); }
		if(!unchanged()){ return stop(TransactionResult::Conflict); }
		if(!loadKeymap(map_,board_,staged_.data(),Size)){ return stop(TransactionResult::Invalid); }
		return stop(TransactionResult::Ok);
	}
};
}

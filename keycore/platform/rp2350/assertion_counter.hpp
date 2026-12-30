#pragma once
#include "device_keys.hpp"
#include <mbedtls/constant_time.h>

namespace keycore { namespace rp2350 {
// 0129。署名用の機器共通カウンターを独立アンカーに置く評価用アダプター。
// 製造登録時の版1を0回とする。署名直前に1段進め、失敗しても値を戻さない。
template<class Channel> class AssertionCounter {
	using Word=std::uint32_t;
	using Byte=std::uint8_t;
	using Write=OwnerAnchorWrite;
	const AnchorScope scope_;
	DeviceKeys::LogAuth auth_;
	IndependentAnchor<Channel> anchor_;
	OwnerAnchor current_{};
	Word proposed_=0,consumed_=0;
	enum class Phase { Fresh, Active, Stopped };
	Phase phase_=Phase::Fresh;
	bool busy_=false;
	struct Lock {
		AssertionCounter& owner;
		explicit Lock(AssertionCounter& o):owner(o){ owner.busy_=true; }
		~Lock(){ owner.busy_=false; }
	};
	bool stop(){ phase_=Phase::Stopped; return false; }
	bool bound() const{
		return phase_!=Phase::Stopped && scope_.purpose==AnchorPurpose::Assertion &&
			scope_.object==Object && auth_.bound();
	}
	bool tag(Word revision,OwnerAnchor& out){
		out={};
		if(!revision || !bound()){ return false; }
		std::array<Byte,52> data{{'K','C','S','C',1,static_cast<Byte>(scope_.purpose),0,0}};
		std::copy(scope_.device.begin(),scope_.device.end(),data.begin()+8);
		std::copy(scope_.key.begin(),scope_.key.end(),data.begin()+24);
		vault_data_detail::put32(data.data()+40,scope_.generation);
		vault_data_detail::put32(data.data()+44,scope_.object);
		vault_data_detail::put32(data.data()+48,revision);
		if(!auth_.mac(data.data(),data.size(),out.tag.data())){ return false; }
		out.revision=revision;
		return true;
	}
	bool read(){
		OwnerAnchor observed,expected;
		if(!bound() || !anchor_.load(observed) || !tag(observed.revision,expected) ||
			mbedtls_ct_memcmp(observed.tag.data(),expected.tag.data(),observed.tag.size()) ||
			!bound()){ return stop(); }
		current_=observed;
		return true;
	}
	template<class Guard> bool advance(Guard guard){
		OwnerAnchor after;
		auto valid=[&](){ return bound() && guard() && bound(); };
		// 応答消失は同じインスタンスで再送しない。新セッションで真正な現在値を読む。
		if(!valid() || !anchor_.hasCommitCapacity() || !tag(current_.revision+1,after) ||
			anchor_.replace(current_,after,valid)!=Write::Saved || !valid() || !read() ||
			!(current_==after) || !valid()){ return stop(); }
		return true;
	}
public:
	static constexpr Word Object=0x4b435343;
	AssertionCounter(DeviceKeys& keys,Channel& channel,const AnchorScope& scope,const AnchorId& session)
		:scope_(scope),auth_(keys,scope),anchor_(channel,scope,session){}
	AssertionCounter(const AssertionCounter&)=delete;
	AssertionCounter& operator=(const AssertionCounter&)=delete;
	bool stopped() const{ return phase_==Phase::Stopped; }
	bool boundTo(const AnchorId& device,const AnchorId& key,Word generation) const{
		return phase_==Phase::Active && bound() && scope_.device==device && scope_.key==key && scope_.generation==generation;
	}
	// 初回登録専用。認証済みの未使用領域と独立した製造承認の両方を必須とする。
	template<class Guard> bool enroll(Guard guard){
		if(busy_ || phase_!=Phase::Fresh){ return stop(); }
		Lock lock(*this);
		if(!bound() || !guard() || !bound() || !anchor_.load(current_) || !(current_==OwnerAnchor{}) ||
			!anchor_.hasCommitCapacity(2) || !advance(guard)){ return stop(); }
		phase_=Phase::Active;
		return true;
	}
	// 生成や初期化を伴わない。撤去・枯渇や初期状態への巻戻しでは停止する。
	bool open(){
		if(busy_ || phase_!=Phase::Fresh){ return stop(); }
		Lock lock(*this);
		if(!read() || !anchor_.hasCommitCapacity()){ return stop(); }
		phase_=Phase::Active;
		return true;
	}
	// 登録時は現在値を返す。認証の予約・消費や記録の更新を行わない。
	bool snapshot(Word& count){
		count=0;
		if(busy_ || phase_!=Phase::Active){ return stop(); }
		Lock lock(*this);
		if(proposed_ || consumed_ || !read() || !anchor_.hasCommitCapacity()){ return stop(); }
		count=current_.revision-1;
		return true;
	}
	bool next(Word& count){
		count=0;
		if(busy_ || phase_!=Phase::Active){ return stop(); }
		Lock lock(*this);
		if(proposed_ || consumed_ || !read() || !anchor_.hasCommitCapacity()){ return stop(); }
		count=proposed_=current_.revision;
		return true;
	}
	// 物理承認後の1操作でのみ呼ぶ。競合・失効・確定不明はすべて署名禁止。
	template<class Guard> bool consume(Word count,Guard guard){
		if(busy_ || phase_!=Phase::Active){ return stop(); }
		Lock lock(*this);
		if(!count || count!=proposed_ || count!=current_.revision || !bound() || !guard() || !read() ||
			count!=current_.revision || !advance(guard)){ return stop(); }
		proposed_=0; consumed_=count;
		return true;
	}
	// 途中の取消では予約だけを破棄する。既に確定した番号を戻す経路は設けない。
	void cancel(){
		if(busy_){ stop(); }
		proposed_=consumed_=0;
	}
	// 署名を外へ返す直前にも独立側の現在値を再確認する。
	bool confirmed(Word count){
		if(busy_ || phase_!=Phase::Active){ return stop(); }
		Lock lock(*this);
		if(!count || count!=consumed_ || count>=UINT32_MAX || !read() || count+1!=current_.revision){ return stop(); }
		consumed_=0;
		return true;
	}
};
}}

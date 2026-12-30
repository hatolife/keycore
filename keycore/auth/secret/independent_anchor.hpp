#pragma once
#include "manager_owner_anchored_log.hpp"

namespace keycore {
// 0092。アンカーは個体・認証鍵・鍵世代・用途・対象領域の組に対して一意に製造登録する。
enum class AnchorPurpose:std::uint8_t { Owner=1, Oath, Vault, Attempts, Presence, Recovery, Client, Element, Firmware, Assertion };
using AnchorId=std::array<std::uint8_t,16>;
struct AnchorScope {
	AnchorId device{}, key{};
	std::uint32_t generation=0, object=0;
	AnchorPurpose purpose{};
	bool valid() const{
		return device!=AnchorId{} && key!=AnchorId{} && generation && object &&
			purpose>=AnchorPurpose::Owner && purpose<=AnchorPurpose::Assertion;
	}
};
inline bool operator==(const AnchorScope& a,const AnchorScope& b){
	return a.device==b.device && a.key==b.key && a.generation==b.generation && a.object==b.object && a.purpose==b.purpose;
}
enum class AnchorOperation:std::uint8_t { Read=1, Replace };
struct AnchorRequest {
	AnchorScope scope{};
	AnchorId session{};
	std::uint32_t sequence=0;
	AnchorOperation operation{};
	OwnerAnchor before{}, after{};
};
inline bool operator==(const AnchorRequest& a,const AnchorRequest& b){
	return a.scope==b.scope && a.session==b.session && a.sequence==b.sequence &&
		a.operation==b.operation && a.before==b.before && a.after==b.after;
}
enum class AnchorState:std::uint8_t { Unknown, Virgin, Active, Revoked, Exhausted };
enum class AnchorStatus:std::uint8_t { Unknown, Read, Saved, Conflict, Denied, Failed };
struct AnchorReceipt {
	AnchorRequest request{};
	AnchorState state=AnchorState::Unknown;
	AnchorStatus status=AnchorStatus::Unknown;
	OwnerAnchor current{};
	// 保証できる残りの確定回数。製造時に設定し、読取り・失敗でも増加を許さない。
	std::uint32_t remaining=0;
};
enum class AnchorResolution { Blocked, Previous, Committed };

// Channelの契約はdocs/independent-anchor.mdを参照。認証済みで新鮮な応答だけをtrueで返す。
// sessionは作成ごとに新しい信頼済み乱数。通信認証・不揮発なCASをこのクラスで代替しない。
// 単一の保護された文脈がFlashとアンカーを排他所有する。複数コアから直接共有しない。
template<class Channel> class IndependentAnchor {
	Channel& channel_;
	const AnchorScope scope_;
	const AnchorId session_;
	enum class State { Initial, Ready, Busy, Pending, Stopped };
	State state_=State::Initial;
	OwnerAnchor current_{}, pending_{};
	bool pendingAuthorized_=false;
	std::uint32_t sequence_=0, remaining_=UINT32_MAX;

	bool stop(){ state_=State::Stopped; return false; }
	bool begin(AnchorRequest& request,AnchorOperation operation){
		if(!scope_.valid() || session_==AnchorId{} || sequence_==UINT32_MAX){ return stop(); }
		state_=State::Busy;
		request.scope=scope_; request.session=session_; request.sequence=++sequence_;
		request.operation=operation;
		return true;
	}
	bool valid(const AnchorRequest& request,const AnchorReceipt& receipt) const{
		if(!(request==receipt.request) || !receipt.remaining || receipt.remaining>remaining_){ return false; }
		if(receipt.state==AnchorState::Virgin){ return receipt.current==OwnerAnchor{}; }
		return receipt.state==AnchorState::Active && receipt.current.revision && receipt.current.tag!=OwnerAnchor{}.tag;
	}
	bool read(AnchorReceipt& receipt){
		AnchorRequest request;
		return begin(request,AnchorOperation::Read) && channel_.read(request,receipt) &&
			receipt.status==AnchorStatus::Read && valid(request,receipt);
	}
	void accept(const AnchorReceipt& receipt){
		current_=receipt.current;
		remaining_=receipt.remaining;
		pending_={}; pendingAuthorized_=false;
		state_=State::Ready;
	}
public:
	IndependentAnchor(Channel& channel,const AnchorScope& scope,const AnchorId& session)
		:channel_(channel),scope_(scope),session_(session){}
	IndependentAnchor(const IndependentAnchor&)=delete;
	IndependentAnchor& operator=(const IndependentAnchor&)=delete;

	bool load(OwnerAnchor& out){
		if(state_!=State::Initial && state_!=State::Ready){ return false; }
		const bool first=state_==State::Initial;
		AnchorReceipt receipt;
		if(!read(receipt) || (!first && !(receipt.current==current_))){ return stop(); }
		accept(receipt);
		out=current_;
		return true;
	}

	// 直近の認証済み応答で不足が判明していれば、非現用Flashの消去も始めない。
	// 事前の残量確認に認可や確定効果はない。比較交換の直前にも検査する。
	bool hasCommitCapacity(std::uint32_t count=1) const{
		return state_==State::Ready && count && remaining_>count && count<=UINT32_MAX-current_.revision;
	}

	// 要求と応答の領域をFlash書込み側の大きなフレームへインライン展開しない。
	template<class Guard> [[gnu::noinline]] OwnerAnchorWrite replace(const OwnerAnchor& before,const OwnerAnchor& after,Guard guard){
		using W=OwnerAnchorWrite;
		if(state_!=State::Ready){ return W::Failed; }
		if(!(before==current_)){ return W::Conflict; }
		// 最後の保証回数は使い切らない。版の折返し、飛越し、空のタグを許さない。
		if(!hasCommitCapacity() || after.revision!=before.revision+1 ||
			after.tag==OwnerAnchor{}.tag || after.tag==before.tag){ return W::Failed; }
		AnchorRequest request;
		if(!begin(request,AnchorOperation::Replace)){ return W::Failed; }
		request.before=current_; request.after=after;
		// 呼出し側の参照を確定判定に再利用しない。確定直前の再許可は一度だけ有効。
		if(!guard()){ state_=State::Ready; return W::Denied; }
		bool checked=false, permitted=false;
		auto authorize=[&](){
			if(checked){ permitted=false; return false; }
			checked=true;
			permitted=guard();
			return permitted;
		};
		AnchorReceipt receipt;
		if(channel_.replace(request,authorize,receipt) && valid(request,receipt)){
			if(receipt.status==AnchorStatus::Saved && permitted && receipt.current==request.after &&
				receipt.remaining<remaining_){
				accept(receipt); return W::Saved;
			}
			if(receipt.status==AnchorStatus::Conflict){ stop(); return W::Conflict; }
			if(receipt.current==current_ && (receipt.status==AnchorStatus::Denied || receipt.status==AnchorStatus::Failed)){
				accept(receipt);
				return receipt.status==AnchorStatus::Denied?W::Denied:W::Failed;
			}
		}
		pending_=request.after; pendingAuthorized_=permitted;
		state_=State::Pending;
		return W::Uncertain;
	}

	// 再送せず、認証付きの新規読取りで一意に復旧する。旧Logは停止したまま破棄し、新規LogでMACを検証する。
	AnchorResolution reconcile(){
		if(state_!=State::Pending){ return AnchorResolution::Blocked; }
		AnchorReceipt receipt;
		if(read(receipt)){
			if(receipt.current==current_){ accept(receipt); return AnchorResolution::Previous; }
			if(pendingAuthorized_ && receipt.current==pending_ && receipt.remaining<remaining_){ accept(receipt); return AnchorResolution::Committed; }
		}
		stop();
		return AnchorResolution::Blocked;
	}
};
}

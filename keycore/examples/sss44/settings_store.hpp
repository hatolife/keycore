#pragma once
#include "history_flash.hpp"
#include <history_hid_protocol.hpp>

namespace sss44 {
// 評価用ボード内部の保存機構。呼出し元が読み取り権限、物理承認とUSBの完了を検証する。
// 予約中の画像は外部に公開せず、直前のRAM設定に対しても一致を要求する。
template<class Device> class SettingsStore {
	using Port=HistoryFlash<Device>;
	using Image=HistoryMapping::Image;
	using Legacy=HistoryMapping::Legacy;
	using Snapshot=keycore::HistorySnapshot<HistoryMapping::Codec::ImageBytes,10>;
	using Service=keycore::HistoryReservedService<Snapshot,256,4096,Port,Legacy{}.size()>;
	using Edit=keycore::HistoryEditRequest;
	using Kind=keycore::HistoryEditKind;
	using Limits=keycore::HistoryLimits;
	using Context=keycore::HistoryResizeContext;
	using Word=std::uint32_t;
	using Serial=std::uint64_t;
	enum class Plan { None, Save, Edit, Resize };
public:
	using View=typename Service::View;
	using Result=keycore::HistoryStoreResult;
	using Source=keycore::HistoryBootSource;
	struct Request {
		Context context{};
		Serial number=0;
		bool operator==(const Request& r) const{
			return number && number==r.number && context.device==r.context.device &&
				context.session==r.context.session && context.revision==r.context.revision;
		}
	};
private:
	using R=Result;
	HistoryMapping map_;
	Port port_;
	Service service_;
	Snapshot scratch_{};
	keycore::HistoryHidCache cache_;
	Legacy legacy_{};
	Image captured_{},committed_{};
	const Serial device_;
	Serial serial_=0,proposal_=0;
	Request request_{};
	Source source_=Source::Invalid;
	Word revision_=0;
	Plan plan_=Plan::None;
	Edit edit_{};
	Limits limits_{},requested_{};
	std::array<Word,10> selected_{};
	std::size_t count_=0;
	bool booted_=false,busy_=false,install_=false,canceled_=false;
	struct Lease {
		SettingsStore& self;
		explicit Lease(SettingsStore& s):self(s){ self.busy_=true; }
		~Lease(){ self.busy_=false; }
	};
	auto converter() const{
		return [this](Word board,const Legacy& old,Image& out){ return map_.codec().fromLegacy(board,old,out); };
	}
	const Image* active() const{
		for(std::size_t i=0;i<scratch_.count;++i){
			if(scratch_.entries[i].info.active){ return &scratch_.entries[i].image; }
		}
		return nullptr;
	}
	void clear(){
		service_.cancel(); map_.discard();
		plan_=Plan::None; request_={}; proposal_=0; install_=false; canceled_=false;
	}
	R finish(R r){
		if(r!=R::Pending){ clear(); }
		if(r==R::CommitUncertain){ source_=Source::Invalid; }
		return r;
	}
	bool available() const{ return !busy_ && ready() && !pending(); }
	template<class Guard> bool valid(Guard& guard) const{
		return !canceled_ && guard() && !canceled_ && map_.matches(captured_);
	}
	bool reserve(Serial session,Word revision){
		return session && revision==revision_ && serial_!=UINT64_MAX && map_.capture(legacy_,captured_);
	}
	Request issue(Plan plan,Serial session){
		plan_=plan;
		request_={{device_,session,revision_},++serial_};
		return request_;
	}
public:
	explicit SettingsStore(RamMapping& map,Device& port,Serial device)
		:map_(map),port_(port),service_(port_,HistoryLayout::geometry()),device_(device){}
	SettingsStore(const SettingsStore&)=delete;
	SettingsStore& operator=(const SettingsStore&)=delete;
	bool ready() const{ return booted_ && source_!=Source::Invalid && !port_.faulted() && !service_.faulted(); }
	bool pending() const{ return plan_!=Plan::None; }
	Source source() const{ return ready()?source_:Source::Invalid; }
	// ボードが停止区間の内側で最後に照合する。新しい予約や承認は生成しない。
	bool finalCheck(Request request,const HistoryLayout& layout) const{
		return busy_ && ready() && !canceled_ && request==request_ && service_.pending() &&
			port_.finalLayout(layout) && map_.matches(captured_);
	}
	Word revision() const{ return ready()?revision_:0; }
	Limits limits() const{ return ready()?limits_:Limits{0,0}; }
	// 設定HIDからは確定済みのメタデータだけを返す。呼出し元でBasicと接続を再検査する。
	std::uint8_t diagnostic(const keycore::ConfigPacket& p,keycore::ConfigPacket& out) const{
		if(busy_ || &p==&out){ return 5; }
		if(p[1]==20){
			for(std::size_t i=4;i<p.size();++i){ if(p[i]){ return 2; } }
			cache_.diagnostic(out,source(),limits(),ready(),revision());
			return 0;
		}
		if(p[1]!=21 && p[1]!=22){ return 3; }
		return cache_.entry(p,out,ready(),revision(),p[1]==22);
	}
	// 起動時にだけ呼ぶ。設定を一度も確定していない場合は既定値を保持する。
	bool boot(){
		if(busy_ || booted_ || !device_ || !map_.idle()){ return false; }
		Lease lease(*this);
		booted_=true;
		if(port_.enter()!=keycore::FlashEnter::Acquired){ return false; }
		const auto from=service_.bootProbe(scratch_,legacy_,AuthBoardId,{3,3},map_.codec(),converter());
		if(!port_.leave() || from==Source::Invalid || canceled_){ return false; }
		if(from!=Source::Empty && (!active() || !map_.stage(*active()) || !map_.install())){ return false; }
		if(from!=Source::Empty){ committed_=*active(); }
		source_=from; revision_=scratch_.revision; limits_=scratch_.limits; cache_.remember(scratch_);
		return true;
	}
	void cancel(){
		if(busy_){ canceled_=true; return; }
		clear();
	}
	template<class Guard> bool list(Serial session,View& view,Guard guard){
		view={};
		if(!available() || source_!=Source::Current || !session){ return false; }
		Lease lease(*this);
		if(!service_.listCommitted(scratch_,AuthBoardId,{device_,session,revision_},view,map_.codec(),guard) ||
			canceled_){ view={}; clear(); return false; }
		return true;
	}
	template<class Guard> Request save(Serial session,Word revision,Guard guard){
		if(!available()){ return {}; }
		Lease lease(*this);
		if(!guard() || !reserve(session,revision) || !valid(guard)){ clear(); return {}; }
		return issue(Plan::Save,session);
	}
	template<class Guard> Request edit(Serial session,Word revision,const Edit& command,keycore::HistoryEditStatus& status,Guard guard){
		using Status=keycore::HistoryEditStatus;
		status=Status::Invalid;
		if(!available() || source_!=Source::Current){ return {}; }
		Lease lease(*this);
		if(!guard() || !reserve(session,revision)){ clear(); return {}; }
		edit_=command;
		install_=edit_.kind==Kind::SelectProfile || edit_.kind==Kind::RestoreHistory;
		// 未保存の試験適用をプロファイル切替・履歴復元で破棄しない。
		if(install_ && captured_!=committed_){ status=Status::Conflict; clear(); return {}; }
		if(!service_.prepareEditCompact(scratch_,AuthBoardId,{device_,session,revision_},edit_,status,proposal_,map_.codec(),guard) ||
			!valid(guard)){ status=Status::Invalid; clear(); return {}; }
		if(status!=Status::Ready || !proposal_){ clear(); return {}; }
		return issue(Plan::Edit,session);
	}
	template<class Guard> Request resize(Serial session,Word revision,Limits target,const Word* removed,std::size_t n,View& view,Guard guard){
		view={};
		if(!available() || source_!=Source::Current || n>selected_.size() || (n && !removed)){ return {}; }
		Lease lease(*this);
		if(!guard() || !reserve(session,revision)){ clear(); return {}; }
		requested_=target; count_=n;
		if(n){ std::copy_n(removed,n,selected_.begin()); }
		if(!service_.prepareCompact(scratch_,AuthBoardId,{device_,session,revision_},target,selected_.data(),n,view,map_.codec(),guard) ||
			!valid(guard)){ view={}; clear(); return {}; }
		if(view.status!=keycore::HistorySnapshotResizeStatus::AwaitingConfirmation || !view.proposal){ clear(); return {}; }
		proposal_=view.proposal;
		return issue(Plan::Resize,session);
	}
	// 設定HID専用。編集要求の受信中はFlashに触れず、物理承認と転送完了の後に候補を検査する。
	template<class Guard> Request queue(Serial session,const std::uint8_t* bytes,std::size_t n,Guard guard){
		keycore::HistoryHidCommand c;
		if(!available() || source_!=Source::Current || !keycore::HistoryHidCommand::decode(bytes,n,revision_,c)){ return {}; }
		Lease lease(*this);
		if(!guard() || !reserve(session,revision_) || !valid(guard)){ clear(); return {}; }
		if(c.resize){
			requested_=c.limits; selected_=c.selected; count_=c.count;
			return issue(Plan::Resize,session);
		}
		edit_=c.edit;
		install_=edit_.kind==Kind::SelectProfile || edit_.kind==Kind::RestoreHistory;
		if(install_ && captured_!=committed_){ clear(); return {}; }
		return issue(Plan::Edit,session);
	}
	// 予約番号・個体・接続・履歴版がすべて一致し、対象に対応する物理許可が消費済みの場合だけ準備する。
	template<class Guard> R confirm(Request request,bool confirmed,Guard guard){
		if(busy_ || !pending() || service_.pending()){ return R::Conflict; }
		Lease lease(*this);
		auto live=[&](){ return valid(guard); };
		if(!ready() || !(request==request_) || !confirmed || !live()){ return finish(R::Denied); }
		R r=R::Invalid;
		switch(plan_){
		case Plan::Save:
			r=service_.beginActiveSave(scratch_,legacy_,captured_,AuthBoardId,limits_,source_,revision_,map_.codec(),converter(),live);
			break;
		case Plan::Edit:
			if(!proposal_){
				using E=keycore::HistoryEditStatus;
				E status{};
				if(!service_.prepareEditCompact(scratch_,AuthBoardId,request_.context,edit_,status,proposal_,map_.codec(),live) ||
					!live()){ return finish(R::Denied); }
				if(status!=E::Ready || !proposal_){ return finish(status==E::Unchanged?R::Unchanged:R::Conflict); }
			}
			r=service_.confirmEditCompact(scratch_,AuthBoardId,request_.context,edit_,proposal_,true,map_.codec(),live);
			break;
		case Plan::Resize:
			if(!proposal_){
				using S=keycore::HistorySnapshotResizeStatus;
				View view{};
				if(!service_.prepareCompact(scratch_,AuthBoardId,request_.context,requested_,selected_.data(),count_,view,map_.codec(),live) ||
					!live()){ return finish(R::Denied); }
				if(view.status!=S::AwaitingConfirmation || !view.proposal){
					return finish(view.status==S::Unchanged?R::Unchanged:R::Conflict);
				}
				proposal_=view.proposal;
			}
			r=service_.confirmCompact(scratch_,AuthBoardId,request_.context,requested_,selected_.data(),count_,proposal_,true,map_.codec(),live);
			break;
		default: break;
		}
		if(r!=R::Pending){ return finish(r); }
		if(!live() || !active() || (install_ && !map_.stage(*active()))){ return finish(R::Aborted); }
		return r;
	}
	template<class Guard> R advance(Request request,Guard guard){
		if(busy_ || !service_.pending()){ return R::Conflict; }
		Lease lease(*this);
		auto live=[&](){ return valid(guard); };
		if(!ready() || !(request==request_) || !live()){ return finish(R::Aborted); }
		port_.enableStep(true);
		const auto r=service_.advance(live);
		port_.enableStep(false);
		if(r==R::Saved){
			// 確定後の取消や入力再開では、古いRAMのまま実行せず再起動と読戻しを要求する。
			if(!active() || !live() || (install_ && !map_.install())){ return finish(R::CommitUncertain); }
			committed_=*active(); source_=Source::Current;
			revision_=scratch_.revision; limits_=scratch_.limits; cache_.remember(scratch_);
		}else if(r==R::Pending && !live()){ return finish(R::Aborted); }
		return finish(r);
	}
};
}

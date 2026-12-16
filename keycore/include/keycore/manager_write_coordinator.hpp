#pragma once
#include <keycore/manager_owner_session.hpp>
#include <keycore/manager_write_fence.hpp>
namespace keycore {
// 既存の権限・本人認証・物理承認・排他を一つの設定書込み境界にまとめる。
// 単一実行文脈専用。channel、transport、targetは検証済みの内部接続・予約層から渡す。
class ManagerWriteCoordinator {
	ManagerAccess& access_;
	ManagerOwnerSession& owner_;
	ManagerWriteFence fence_;
	ManagerWriteTarget pending_{},active_{};
	ManagerTransport transport_=ManagerTransport::Http;
	std::uint32_t pendingSession_=0,activeSession_=0,requested_=0;
	std::uint64_t serial_=0,fidoGeneration_=1,activeTicket_=0;
	bool physicalRequired_=false,authentication_=false;
	void* otpContext_=nullptr;
	bool (*otpPermit_)(void*)=nullptr;
	static bool operation(ManagerWriteKind kind,ManagerOperation& op){
		switch(kind){
		case ManagerWriteKind::Apply: op=ManagerOperation::ApplyKeymap; return true;
		case ManagerWriteKind::Save: op=ManagerOperation::SaveKeymap; return true;
		case ManagerWriteKind::ProtectedSetting: op=ManagerOperation::ChangeProtectedSetting; return true;
		case ManagerWriteKind::DeletePasskey: op=ManagerOperation::DeletePasskey; return true;
		case ManagerWriteKind::ExportInventory: op=ManagerOperation::ExportBackup; return true;
		case ManagerWriteKind::RecheckPasskeyMetadata: op=ManagerOperation::RecheckPasskeyMetadata; return true;
		case ManagerWriteKind::ImportPasskeyMetadata: op=ManagerOperation::ImportPasskeyMetadata; return true;
		case ManagerWriteKind::AssociateRecoveryDevice: op=ManagerOperation::AssociateRecoveryDevice; return true;
		case ManagerWriteKind::EditPasskeyMetadata: op=ManagerOperation::EditPasskeyMetadata; return true;
		case ManagerWriteKind::Reset: op=ManagerOperation::FactoryReset; return true;
		case ManagerWriteKind::RegisterOtp: op=ManagerOperation::RegisterOtp; return true;
		case ManagerWriteKind::DeleteOtp: op=ManagerOperation::DeleteOtp; return true;
		case ManagerWriteKind::SynchronizeOtpTime: op=ManagerOperation::SynchronizeOtpTime; return true;
		case ManagerWriteKind::ReadOtpCodeFresh:
		case ManagerWriteKind::ReadOtpCodePhysicalFresh:
		case ManagerWriteKind::AuthorizePhysicalOtpFresh: op=ManagerOperation::ReadOtpCodeFresh; return true;
		case ManagerWriteKind::ChangeOtpPolicy: op=ManagerOperation::ChangeOtpPolicy; return true;
		case ManagerWriteKind::RequestOtpHidFresh: op=ManagerOperation::RequestOtpHidFresh; return true;
		case ManagerWriteKind::SetOtpBinding: op=ManagerOperation::SetOtpBinding; return true;
		case ManagerWriteKind::UnlockOtpFeature: op=ManagerOperation::UnlockOtpFeature; return true;
		case ManagerWriteKind::ImportBackup: op=ManagerOperation::ImportBackup; return true;
		case ManagerWriteKind::RegisterClient: op=ManagerOperation::RegisterClient; return true;
		case ManagerWriteKind::RevokeClient: op=ManagerOperation::RevokeClient; return true;
		default: return false;
		}
	}
	// 予約の消費・取消と同じ対象の再認証を一緒に失効させる。
	void clear(){
		ManagerOperation op{};
		if(pending_.target && pendingSession_ && operation(pending_.kind,op)){ owner_.cancelReauth(pending_.channel,op,pending_.target); }
		pending_={}; pendingSession_=0; physicalRequired_=false;
	}
	bool sameOwner(const ManagerWriteTarget& t,std::uint32_t session,std::uint32_t now){
		if(t.kind==ManagerWriteKind::EnrollOwner || t.kind==ManagerWriteKind::AuthenticateOwner || t.kind==ManagerWriteKind::RecoverOwner){ return !session && access_.admit(ManagerOperation::OwnerAuthenticate,{ManagerTransport::VerifiedHttps,false,false,false,false,t.generation}); }
		if(!session){ return access_.mode()==ManagerMode::Basic; }
		return access_.mode()==ManagerMode::Secure && owner_.sessionId(t.channel,now)==session;
	}
	bool poll(std::uint32_t now){
		if(!fence_.poll(access_.generation(),now)){ clear(); return false; }
		if(pending_.target && (pending_.generation!=access_.generation() || now-requested_>=30000u || !sameOwner(pending_,pendingSession_,now))){ fence_.invalidate(); clear(); }
		return true;
	}
public:
	ManagerWriteCoordinator(ManagerAccess& access,ManagerOwnerSession& owner):access_(access),owner_(owner){}
	bool usesOwner(const ManagerAccess& access,const ManagerOwnerSession& owner) const{ return &access_==&access && &owner_==&owner; }
	bool usesAccess(const ManagerAccess& access) const{ return &access_==&access; }
	bool reserve(const ManagerWriteTarget& t,ManagerTransport transport,std::uint32_t now){
		ManagerOperation op{};
		if(!poll(now) || pending_.target || !operation(t.kind,op) || t.generation!=access_.generation()){ return false; }
		std::uint32_t session=0;
		if(access_.mode()==ManagerMode::Secure){ session=owner_.sessionId(t.channel,now); if(!session){ return false; } }
		else if(access_.mode()!=ManagerMode::Basic){ return false; }
		ManagerEvidence evidence{transport,session!=0,true,true,false,t.generation};
		if(!access_.admit(op,evidence) || !fence_.reserve(t,access_.generation(),now)){ return false; }
		evidence.physicalApproval=false;
		physicalRequired_=t.kind==ManagerWriteKind::ReadOtpCodePhysicalFresh || !access_.admit(op,evidence);
		pending_=t; pendingSession_=session; transport_=transport; requested_=now; serial_=t.target; return true;
	}
	// 対象番号は全操作で共有し、ホストから指定された番号を新規予約に使わない。
	bool reserveNew(ManagerWriteKind kind,std::uint64_t channel,ManagerTransport transport,std::uint32_t now,ManagerWriteTarget& out){
		out={}; if(serial_==UINT64_MAX){ return false; }
		const ManagerWriteTarget t{access_.generation(),channel,serial_+1,kind};
		if(!reserve(t,transport,now)){ return false; }
		out=t; return true;
	}
	// 承認キーの予約拡大は、既定の操作別再認証に加え、同じ予約に対する新規物理承認を必須にする。
	bool reservePresenceExpansion(std::uint64_t channel,ManagerTransport transport,std::uint32_t now,ManagerWriteTarget& out){
		out={};
		if(transport!=ManagerTransport::VerifiedHttps || access_.mode()!=ManagerMode::Secure ||
			!reserveNew(ManagerWriteKind::ProtectedSetting,channel,transport,now,out)){ return false; }
		physicalRequired_=true; return true;
	}
	// 初回所有者登録専用。Virginは保護ストアを検証した内部結果とし、一般書込みの未認証許可には使用しない。
	bool reserveEnrollment(std::uint64_t channel,ManagerTransport transport,std::uint32_t now,bool virgin,ManagerWriteTarget& out){
		out={};
		if(!virgin || !poll(now) || pending_.target || serial_==UINT64_MAX || transport!=ManagerTransport::VerifiedHttps || !access_.admit(ManagerOperation::OwnerAuthenticate,{transport,false,false,false,false,access_.generation()})){ return false; }
		const ManagerWriteTarget t{access_.generation(),channel,serial_+1,ManagerWriteKind::EnrollOwner};
		if(!fence_.reserve(t,access_.generation(),now)){ return false; }
		pending_=t; pendingSession_=0; physicalRequired_=true; transport_=transport; requested_=now; serial_=t.target; out=t; return true;
	}
	// 一般beginWriteでは登録予約を消費できない。毎回新しい物理承認を要求する。
	std::uint64_t beginEnrollment(const ManagerWriteTarget& t,ManagerTransport transport,std::uint32_t now,bool virgin){
		if(active_.target || !poll(now) || !(pending_==t) || t.kind!=ManagerWriteKind::EnrollOwner){ return 0; }
		if(!virgin || transport!=ManagerTransport::VerifiedHttps || transport!=transport_ || !sameOwner(t,0,now)){ cancelReservation(t); return 0; }
		const auto id=fence_.beginWrite(t,true,access_.generation(),now); clear();
		if(!id){ return 0; }
		active_=t; activeSession_=0; activeTicket_=id; return id;
	}
	// 所有者復旧専用。真正な登録済み状態と新規物理承認を要求する。
	bool reserveRecovery(std::uint64_t channel,ManagerTransport transport,std::uint32_t now,bool occupied,ManagerWriteTarget& out){
		out={};
		if(!occupied || !poll(now) || pending_.target || serial_==UINT64_MAX || transport!=ManagerTransport::VerifiedHttps || !access_.admit(ManagerOperation::OwnerAuthenticate,{transport,false,false,false,false,access_.generation()})){ return false; }
		const ManagerWriteTarget t{access_.generation(),channel,serial_+1,ManagerWriteKind::RecoverOwner};
		if(!fence_.reserve(t,access_.generation(),now)){ return false; }
		pending_=t; pendingSession_=0; physicalRequired_=true; transport_=transport; requested_=now; serial_=t.target; out=t; return true;
	}
	std::uint64_t beginRecovery(const ManagerWriteTarget& t,ManagerTransport transport,std::uint32_t now,bool occupied){
		if(active_.target || !poll(now) || !(pending_==t) || t.kind!=ManagerWriteKind::RecoverOwner){ return 0; }
		if(!occupied || transport!=ManagerTransport::VerifiedHttps || transport!=transport_ || !sameOwner(t,0,now)){ cancelReservation(t); return 0; }
		const auto id=fence_.beginWrite(t,true,access_.generation(),now); clear();
		if(!id){ return 0; }
		active_=t; activeSession_=0; activeTicket_=id; return id;
	}
	// 認証試行の永続消費と照合・復元だけを即時排他する。現在の内部試行が必要で、物理承認や一般書込み権限は発行しない。
	std::uint64_t beginAuthentication(std::uint64_t channel,ManagerTransport transport,std::uint32_t attempt,std::uint32_t now){
		if(!poll(now) || active_.target || transport!=ManagerTransport::VerifiedHttps || !access_.admit(ManagerOperation::OwnerAuthenticate,{transport,false,false,false,false,access_.generation()}) || !owner_.pendingAttempt(channel,attempt,now)){ return 0; }
		if(pending_.target){
			ManagerOperation op{};
			if(!pendingSession_ || pending_.channel!=channel || transport_!=transport || !operation(pending_.kind,op) || !owner_.pendingReauth(channel,attempt,op,pending_.target,now)){ return 0; }
			const auto id=fence_.beginReservedAuthentication(pending_,access_.generation(),now); if(!id){ return 0; }
			active_=pending_; activeSession_=pendingSession_; activeTicket_=id; authentication_=true; return id;
		}
		if(serial_==UINT64_MAX){ return 0; }
		const ManagerWriteTarget t{access_.generation(),channel,serial_+1,ManagerWriteKind::AuthenticateOwner};
		if(!fence_.reserve(t,access_.generation(),now)){ return 0; }
		serial_=t.target; const auto id=fence_.beginWrite(t,false,access_.generation(),now);
		if(!id){ return 0; }
		active_=t; activeSession_=0; activeTicket_=id; authentication_=true; return id;
	}
	bool reservationValid(const ManagerWriteTarget& t,std::uint32_t now){ return poll(now) && pending_.target && pending_==t; }
	// 信頼済み本体の物理入力層に、現在承認が必要な対象だけを通知する。
	ManagerWriteTarget physicalTarget(std::uint32_t now){ if(!poll(now) || active_.target || !physicalRequired_){ return {}; } return pending_; }
	bool physicalFor(const ManagerWriteTarget& target,std::uint64_t event,std::uint32_t now){ return target.target && physicalTarget(now)==target && physical(event,now); }
	bool cancelReservation(const ManagerWriteTarget& t){ if(!pending_.target || !(pending_==t)){ return false; } fence_.invalidate(); clear(); return true; }
	// 操作別の再認証は同じ予約に対してのみ開始する。
	std::uint32_t beginReauth(const ManagerWriteTarget& t,std::uint32_t now){
		ManagerOperation op{};
		if(!poll(now) || active_.target || !(pending_==t) || !pendingSession_ || !operation(t.kind,op)){ return 0; }
		return owner_.beginReauth(t.channel,op,t.target,now);
	}
	bool physical(std::uint64_t event,std::uint32_t now){
		const bool ok=poll(now); const bool approved=fence_.physical(event,access_.generation(),now);
		return ok && approved && physicalRequired_;
	}
	std::uint64_t beginWrite(const ManagerWriteTarget& t,ManagerTransport transport,std::uint32_t now){
		if(active_.target || t.kind==ManagerWriteKind::EnrollOwner || t.kind==ManagerWriteKind::AuthenticateOwner || t.kind==ManagerWriteKind::RecoverOwner){ return 0; }
		ManagerOperation op{};
		if(!poll(now) || !(pending_==t) || transport!=transport_ || !operation(t.kind,op)){ fence_.invalidate(); clear(); return 0; }
		const bool physical=physicalRequired_; const auto session=pendingSession_;
		const auto id=fence_.beginWrite(t,physical,access_.generation(),now);
		if(!id){ clear(); return 0; }
		bool allowed=false;
		if(session){ allowed=owner_.admit(t.channel,op,t.target,physical,now); }
		else{ allowed=access_.admit(op,{transport,false,false,physical,false,t.generation}); }
		clear();
		if(!allowed){ fence_.finishWrite(id); return 0; }
		active_=t; activeSession_=session; activeTicket_=id; return id;
	}
	bool canContinue(std::uint64_t id,std::uint32_t now){
		if(otpPermit_){
			if(!id || id!=activeTicket_){ return false; }
			if(access_.mode()!=ManagerMode::Secure || !otpPermit_(otpContext_)){ fence_.invalidate(); }
			return fence_.canContinue(id,access_.generation(),now);
		}
		if(!active_.target){ return false; }
		if(!sameOwner(active_,activeSession_,now)){ fence_.invalidate(); }
		return fence_.canContinue(id,access_.generation(),now);
	}
	// 実FlashポートがIRQ停止中の最終検査で使用する。内部の実行中ticketは外部へ公開しない。
	bool activeWritePermitted(std::uint32_t now){ return activeTicket_ && canContinue(activeTicket_,now); }
	bool writeActive() const{ return activeTicket_!=0; }
	bool finishWrite(std::uint64_t id){ if(!fence_.finishWrite(id)){ return false; } active_={}; activeSession_=0; activeTicket_=0; authentication_=false; otpContext_=nullptr; otpPermit_=nullptr; return true; }
	// 信頼済みローカル走査の同期OTP処理専用。許可は解除世代と物理選択を検査し、再入しない。
	bool physicalOtpAvailable(std::uint32_t now){ return poll(now) && access_.mode()==ManagerMode::Secure && fence_.idle() && !activeTicket_; }
	template<class Clock,class Permit,class Use> bool withPhysicalOtp(Clock clock,Permit permit,Use use){
		if(!physicalOtpAvailable(clock()) || !permit()){ return false; }
		const auto ticket=fence_.beginPhysicalOtp(access_.generation(),clock()); if(!ticket){ return false; }
		activeTicket_=ticket; otpContext_=&permit; otpPermit_=[](void* p){ return (*static_cast<Permit*>(p))(); };
		struct Release { ManagerWriteCoordinator& self; std::uint64_t ticket; ~Release(){ if(ticket){ self.finishWrite(ticket); } } } release{*this,ticket};
		const auto guard=[&](){ return canContinue(ticket,clock()); };
		const bool ok=guard() && use(guard) && guard();
		const bool finished=finishWrite(ticket); release.ticket=0; return ok && finished;
	}
	// 失敗した操作別再認証では、元の物理承認と予約も失効させる。
	bool finishAuthentication(std::uint64_t id,bool accepted){
		if(!authentication_ || !id || id!=activeTicket_){ return false; }
		if(!accepted && pending_.target && pending_==active_){ cancelReservation(pending_); }
		return finishWrite(id);
	}
	void channelClosed(std::uint64_t channel){
		owner_.channelClosed(channel);
		if(channel && (pending_.channel==channel || active_.channel==channel)){ fence_.invalidate(); clear(); }
	}
	void invalidate(){ fence_.invalidate(); clear(); }
	std::uint64_t beginRead(std::uint32_t now){ if(!poll(now)){ return 0; } return fence_.beginRead(); }
	bool finishRead(std::uint64_t id){ return fence_.finishFido(id); }
	// 標準FIDOの変更内容を推測せず、開始ごとに機密一覧を失効させる。周回後もFIDOは停止しない。
	std::uint64_t fidoGeneration() const{ return fidoGeneration_; }
	std::uint64_t beginFido(){ const auto id=fence_.beginFido(); if(id){ clear(); if(fidoGeneration_){ ++fidoGeneration_; } } return id; }
	bool finishFido(std::uint64_t id){ return fence_.finishFido(id); }
};
}

#pragma once
#include <cstdint>
namespace keycore {
enum class ManagerWriteKind : std::uint8_t { Apply, Save, ProtectedSetting, Reset, DeletePasskey, EditPasskeyMetadata, EnrollOwner, AuthenticateOwner, RecoverOwner, RegisterOtp, DeleteOtp, SynchronizeOtpTime, ReadOtpCodeFresh, RequestOtpHidFresh, SetOtpBinding, UnlockOtpFeature, ImportBackup, RegisterClient, RevokeClient, ReadOtpCodePhysicalFresh, ChangeOtpPolicy, AuthorizePhysicalOtpFresh, AssociateRecoveryDevice, ExportInventory, ImportPasskeyMetadata, RecheckPasskeyMetadata };
struct ManagerWriteTarget {
	std::uint32_t generation=0;
	std::uint64_t channel=0,target=0;
	ManagerWriteKind kind=ManagerWriteKind::Apply;
	bool operator==(const ManagerWriteTarget& b) const{ return generation==b.generation && channel==b.channel && target==b.target && kind==b.kind; }
};
// 単一実行文脈で設定書込みとFIDOを排他する。対象番号と物理操作番号は信頼済み内部層で単調発行する。
class ManagerWriteFence {
	std::uint32_t generation_=0,lastClock_=0,requested_=0;
	std::uint64_t lastTarget_=0,lastPhysical_=0,serial_=0,write_=0,fido_=0;
	ManagerWriteTarget pending_{},active_{};
	bool clockSeen_=false,approved_=false,invalidated_=false;
	void clear(){ pending_={}; approved_=false; }
	bool valid(const ManagerWriteTarget& t) const{ return t.generation && t.generation==generation_ && t.channel && t.target && static_cast<unsigned>(t.kind)<=static_cast<unsigned>(ManagerWriteKind::RecheckPasskeyMetadata); }
	std::uint64_t next(){ if(serial_==UINT64_MAX){ return 0; } return ++serial_; }
public:
	ManagerWriteFence()=default;
	ManagerWriteFence(const ManagerWriteFence&)=delete;
	ManagerWriteFence& operator=(const ManagerWriteFence&)=delete;
	void invalidate(){ clear(); if(write_){ invalidated_=true; } }
	bool poll(std::uint32_t generation,std::uint32_t now){
		if(generation_!=generation){ invalidate(); generation_=generation; }
		const bool validClock=!clockSeen_ || now-lastClock_<0x80000000u;
		lastClock_=now; clockSeen_=true;
		if(!validClock || !generation){ invalidate(); return false; }
		if(pending_.target && now-requested_>=30000u){ clear(); }
		if(write_ && now-requested_>=30000u){ invalidated_=true; }
		return true;
	}
	bool reserve(const ManagerWriteTarget& t,std::uint32_t generation,std::uint32_t now){
		if(!poll(generation,now) || !valid(t) || write_ || fido_ || pending_.target || t.target<=lastTarget_){ return false; }
		lastTarget_=t.target; pending_=t; requested_=now; approved_=false; return true;
	}
	// FIDO承認に使われた入力や合成イベントからは呼ばない。古い物理操作番号を受け付けない。
	bool physical(std::uint64_t event,std::uint32_t generation,std::uint32_t now){
		const bool current=poll(generation,now);
		if(!event || event<=lastPhysical_){ return false; }
		lastPhysical_=event;
		if(!current || write_ || fido_ || !pending_.target || approved_){ return false; }
		approved_=true; return true;
	}
	// requirePhysicalは認証済みの本体ポリシーから取得する。対象内容を予約後に差し替えてはならない。
	std::uint64_t beginWrite(const ManagerWriteTarget& t,bool requirePhysical,std::uint32_t generation,std::uint32_t now){
		if(!poll(generation,now) || !valid(t) || write_ || fido_){ return 0; }
		const bool ok=pending_==t && (!requirePhysical || approved_);
		clear(); if(!ok){ return 0; }
		write_=next(); if(write_){ active_=t; invalidated_=false; } return write_;
	}
	// 同じ予約に対する認証試行だけを排他し、対象・物理承認・元の期限を保持する。
	std::uint64_t beginReservedAuthentication(const ManagerWriteTarget& t,std::uint32_t generation,std::uint32_t now){
		if(!poll(generation,now) || !valid(t) || !(pending_==t) || write_ || fido_){ return 0; }
		write_=next(); if(write_){ active_=t; invalidated_=false; } return write_;
	}
	// 失効後は新しい不可逆処理を開始しない。既に開始した処理は安全境界まで排他を維持する。
	bool canContinue(std::uint64_t id,std::uint32_t generation,std::uint32_t now){ return poll(generation,now) && id && id==write_ && !invalidated_ && active_.generation==generation_; }
	bool finishWrite(std::uint64_t id){ if(!id || id!=write_){ return false; } write_=0; active_={}; invalidated_=false; return true; }
	// ローカルOTPの同期処理専用。Manager予約を消費せず、他の保存操作と同じ排他を取得する。
	bool idle() const{ return !write_ && !fido_ && !pending_.target; }
	std::uint64_t beginPhysicalOtp(std::uint32_t generation,std::uint32_t now){
		if(!poll(generation,now) || !idle()){ return 0; }
		write_=next(); if(write_){ active_={}; active_.generation=generation; requested_=now; invalidated_=false; } return write_;
	}
	// 読取りも保存領域を排他するが、他の操作の予約は取り消さない。
	std::uint64_t beginRead(){ if(write_ || fido_ || pending_.target){ return 0; } fido_=next(); return fido_; }
	std::uint64_t beginFido(){ if(write_ || fido_){ return 0; } clear(); fido_=next(); return fido_; }
	bool finishFido(std::uint64_t id){ if(!id || id!=fido_){ return false; } fido_=0; return true; }
};
}

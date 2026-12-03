#pragma once
#include "manager_owner_log.hpp"
#include "manager_owner_record_format.hpp"
namespace keycore {
// Logは認証済み最新画像を返す。Permitは全書込みに共通の本体側許可、Virginは独立した製造状態の確認とする。
// ログ・資格情報・試行回数は単一実行文脈で排他所有し、空ログだけで初回登録を許可しない。
template<class Log,class Permit,class Virgin> class ManagerOwnerStore {
	Log& log_;
	Permit permit_;
	Virgin virgin_;
	const std::uint8_t limit_;
	bool fault_=false;
	static EnrollmentCommit result(OwnerLogWrite r){
		switch(r){
		case OwnerLogWrite::Saved: return EnrollmentCommit::Saved;
		case OwnerLogWrite::Conflict: return EnrollmentCommit::Conflict;
		case OwnerLogWrite::Denied: return EnrollmentCommit::Denied;
		case OwnerLogWrite::Uncertain: return EnrollmentCommit::Uncertain;
		default: return EnrollmentCommit::Failed;
		}
	}
	// 画像のMAC検証後にだけ保存庫IDを取得する。独立した物理巻戻し対策はLogの外側に必要。
	bool decode(RecoverySnapshot& out,const ManagerOwnerImage& image){
		VaultBinding binding; binding.generation=manager_owner_format_detail::get32(image.data()+6);
		std::copy_n(image.begin()+86,binding.vault.size(),binding.vault.begin());
		return decodeManagerOwner(out,binding,image.data(),image.size(),limit_);
	}
	template<class Guard> EnrollmentCommit write(const ManagerOwnerImage* before,const ManagerOwnerImage& next,Guard guard){
		if(fault_){ return EnrollmentCommit::Uncertain; }
		const auto r=log_.append(before,next,[&](){ return permit_() && guard(); });
		if(r==OwnerLogWrite::Uncertain){ fault_=true; }
		return result(r);
	}
	static bool decrement(const ManagerAttemptRecord& a,const ManagerAttemptRecord& b){ return a.credentialGeneration==b.credentialGeneration && a.revision!=0xffffffffu && b.revision==a.revision+1 && a.remaining && b.remaining==a.remaining-1; }
public:
	ManagerOwnerStore(Log& log,Permit permit,Virgin virgin,std::uint8_t limit):log_(log),permit_(permit),virgin_(virgin),limit_(limit){}
	ManagerOwnerStore(const ManagerOwnerStore&)=delete;
	ManagerOwnerStore& operator=(const ManagerOwnerStore&)=delete;
	EnrollmentStoreState initialState(){
		if(fault_ || !limit_){ return EnrollmentStoreState::Unavailable; }
		ManagerOwnerImage image; RecoverySnapshot r;
		switch(log_.load(image)){
		case OwnerLogState::Empty: if(virgin_()){ return EnrollmentStoreState::Virgin; } break;
		case OwnerLogState::Ready: if(decode(r,image)){ return EnrollmentStoreState::Occupied; } break;
		default: break;
		}
		return EnrollmentStoreState::Unavailable;
	}
	bool loadRecovery(RecoverySnapshot& out){
		ManagerOwnerImage image; return !fault_ && log_.load(image)==OwnerLogState::Ready && decode(out,image);
	}
	template<class Guard> EnrollmentCommit commitInitial(const InitialOwnerRecord& record,Guard guard){
		if(initialState()!=EnrollmentStoreState::Virgin){ return EnrollmentCommit::Conflict; }
		RecoverySnapshot next; next.owner=record; next.binding.generation=1;
		std::copy_n(record.keys.begin()+6,next.binding.vault.size(),next.binding.vault.begin());
		const ManagerAttemptRecord first{1,1,limit_}; ManagerOwnerImage image;
		if(!(record.attempts==first) || !(record.recoveryAttempts==first) || !encodeManagerOwner(image,next,limit_)){ return EnrollmentCommit::Failed; }
		return write(nullptr,image,[&](){ return virgin_() && guard(); });
	}
	// ログイン側の試行消費と成功時の復元だけを許可する。他の全フィールドを保持する。
	bool load(ManagerAttemptRecord& out){ RecoverySnapshot r; if(!loadRecovery(r)){ return false; } out=r.owner.attempts; return true; }
	bool replace(const ManagerAttemptRecord& before,const ManagerAttemptRecord& next){
		RecoverySnapshot r; ManagerOwnerImage expected,image;
		if(!loadRecovery(r) || !(r.owner.attempts==before) || !encodeManagerOwner(expected,r,limit_)){ return false; }
		const bool restore=before.credentialGeneration==next.credentialGeneration && before.revision!=0xffffffffu && next.revision==before.revision+1 && before.remaining<limit_ && next.remaining==limit_;
		if(!decrement(before,next) && !restore){ return false; }
		r.owner.attempts=next;
		return encodeManagerOwner(image,r,limit_) && write(&expected,image,[](){ return true; })==EnrollmentCommit::Saved;
	}
	template<class Guard> EnrollmentCommit reserveRecovery(const RecoverySnapshot& before,const RecoverySnapshot& next,Guard guard){
		ManagerOwnerImage expected,image,only;
		auto reserved=before; reserved.owner.recoveryAttempts=next.owner.recoveryAttempts;
		if(!decrement(before.owner.recoveryAttempts,next.owner.recoveryAttempts) || !encodeManagerOwner(expected,before,limit_) || !encodeManagerOwner(image,next,limit_) || !encodeManagerOwner(only,reserved,limit_) || image!=only){ return EnrollmentCommit::Failed; }
		return write(&expected,image,guard);
	}
	// 通常変更は成功した所有者再認証後だけ内部から呼ぶ。復旧キーの試行回数は新しいキーの発行時に初期化する。
	template<class Guard> EnrollmentCommit commitChange(const RecoverySnapshot& before,const RecoverySnapshot& next,Guard guard){
		const auto g=before.binding.generation; const ManagerAttemptRecord first{next.binding.generation,1,limit_};
		ManagerOwnerImage expected,image;
		if(g==0xffffffffu || next.binding.generation!=g+1 || before.binding.vault!=next.binding.vault || before.owner.attempts.remaining!=limit_ || !(next.owner.attempts==first) || !(next.owner.recoveryAttempts==first) || !encodeManagerOwner(expected,before,limit_) || !encodeManagerOwner(image,next,limit_)){ return EnrollmentCommit::Failed; }
		return write(&expected,image,guard);
	}
	template<class Guard> EnrollmentCommit commitRecovery(const RecoverySnapshot& before,const RecoverySnapshot& next,Guard guard){
		const auto g=before.binding.generation; const ManagerAttemptRecord first{next.binding.generation,1,limit_};
		ManagerOwnerImage expected,image;
		if(g==0xffffffffu || next.binding.generation!=g+1 || before.binding.vault!=next.binding.vault || before.owner.recoveryAttempts.remaining>=limit_ || !(next.owner.attempts==first) || !(next.owner.recoveryAttempts==first) || !encodeManagerOwner(expected,before,limit_) || !encodeManagerOwner(image,next,limit_)){ return EnrollmentCommit::Failed; }
		return write(&expected,image,guard);
	}
};
}

#pragma once
#include "local_physical.hpp"
#include <keycore/config_gesture.hpp>
#include <keycore/manager_write_coordinator.hpp>
namespace ss44 {
// Basicは通常設定のみ。Secure評価ではCoordinatorが物理承認を要求した対象を扱う。
enum class ManagerPhysicalScope : std::uint8_t { SettingsOnly, Coordinator };
// 管理モードへの入場とは別に、現在の書込み予約だけを新規ローカル物理操作に拘束する。
class ManagerPhysicalApproval {
	keycore::ManagerWriteCoordinator& coordinator_;
	keycore::ConfigGesture gesture_;
	const std::uint32_t keys_;
	const ManagerPhysicalScope scope_;
	keycore::ManagerWriteTarget target_{};
	std::uint64_t serial_=0;
	std::uint32_t scan_=0,last_=0,releaseMask_=0;
	bool armed_=false,sampled_=false,releasing_=false,approved_=false;
	void clear(){ target_={}; gesture_.reset(); armed_=sampled_=releasing_=approved_=false; releaseMask_=0; }
	void cancel(){ if(target_.target){ coordinator_.cancelReservation(target_); } clear(); }
public:
	ManagerPhysicalApproval(keycore::ManagerWriteCoordinator& coordinator,keycore::ConfigGestureSpec spec,std::uint32_t allowed,ManagerPhysicalScope scope=ManagerPhysicalScope::SettingsOnly):coordinator_(coordinator),gesture_(spec,allowed),keys_(spec.keys),scope_(scope){}
	ManagerPhysicalApproval(const ManagerPhysicalApproval&)=delete;
	ManagerPhysicalApproval& operator=(const ManagerPhysicalApproval&)=delete;
	void reset(){ cancel(); }
	bool waiting() const{ return target_.target && !approved_; }
	bool approved() const{ return target_.target && approved_; }
	// 実走査の直前に捕捉対象を指定する。新しい予約では押下・保持の状態を引き継がない。
	std::uint32_t beforeScan(std::uint32_t now,bool eligible){
		const auto target=coordinator_.physicalTarget(now);
		if(!(target_==target)){ clear(); target_=target; }
		if(!target_.target){ return 0; }
		if(!eligible || !gesture_.valid() || (scope_!=ManagerPhysicalScope::Coordinator && target_.kind!=keycore::ManagerWriteKind::Apply && target_.kind!=keycore::ManagerWriteKind::Save) || (sampled_ && now-last_>5u)){ cancel(); return 0; }
		scan_=now; armed_=true; return keys_;
	}
	// LocalCaptureが採取した単回の実走査を渡す。承認後も次の押下を検出すれば予約を取り消す。
	bool afterScan(std::uint32_t now,bool eligible,const LocalPhysicalSample* sample,bool idle,bool remoteActive){
		const bool armed=armed_; armed_=false;
		if(!target_.target){ return false; }
		if(!eligible || remoteActive || !armed || !coordinator_.reservationValid(target_,now) || now-scan_>5u){ cancel(); return false; }
		if(!sample || sample->now!=scan_){ if(sampled_){ cancel(); } else{ gesture_.reset(); } return false; }
		sampled_=true; last_=sample->now;
		const auto raw=sample->raw,stable=sample->stable;
		if(approved_){ if(raw || stable){ cancel(); } return false; }
		if(releasing_){
			if((raw&~releaseMask_) || (stable&~keys_)){ cancel(); return false; }
			releaseMask_=raw;
			if(raw || stable || !idle){ return false; }
			if(serial_==UINT64_MAX || !coordinator_.physicalFor(target_,++serial_,now)){ cancel(); return false; }
			approved_=true; releasing_=false; return true;
		}
		if(gesture_.sample(target_.generation,true,raw,stable,sample->now)){ releasing_=true; releaseMask_=raw; }
		return false;
	}
};
}

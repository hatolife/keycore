#pragma once
#include "config_approval_policy.hpp"
#include "manager_physical_approval.hpp"
namespace ss44 {
// 明示選択のSecure構成でのみ使用。物理入力はWebBoard相当の実走査から取り出し、
// HTTP/C++の要求引数として承認イベントや押下ビットを受け付けない。
template<class Board> class ManagerSecureApproval {
	keycore::ManagerAccess& access_;
	keycore::ManagerOwnerSession& owner_;
	keycore::ManagerWriteCoordinator& coordinator_;
	Board& board_;
	const bool bound_;
	ManagerPhysicalApproval gate_;
	std::uint32_t usb_=0,trust_=0,mode_=0;
	bool armed_=false,captured_=false;
	void release(){ if(captured_){ board_.releaseApproval(); captured_=false; } }
	void clear(){ release(); gate_.reset(); armed_=false; usb_=trust_=mode_=0; }
	bool current(bool start){
		using keycore::ManagerMode;
		if(!bound_ || access_.mode()!=ManagerMode::Secure){ clear(); return false; }
		const auto usb=board_.usbGeneration(),trust=board_.trustGeneration(),mode=access_.generation();
		if(!ConfigExternalApproval && board_.secureReady() && usb && trust && mode){
			if(start && !mode_){ usb_=usb; trust_=trust; mode_=mode; }
			if(usb==usb_ && trust==trust_ && mode==mode_){ return true; }
		}
		// 同じ操作の途中でUSB再列挙・信頼更新・FIDO割込み・入力停止を跨がせない。
		stop(); return false;
	}
public:
	ManagerSecureApproval(keycore::ManagerAccess& access,keycore::ManagerOwnerSession& owner,keycore::ManagerWriteCoordinator& coordinator,Board& board):
		access_(access),owner_(owner),coordinator_(coordinator),board_(board),
		bound_(owner.usesAccess(access) && coordinator.usesOwner(access,owner)),
		gate_(coordinator,ConfigApprovalGesture,ConfigAllowedKeys,ManagerPhysicalScope::Coordinator){}
	ManagerSecureApproval(const ManagerSecureApproval&)=delete;
	ManagerSecureApproval& operator=(const ManagerSecureApproval&)=delete;
	void stop(){
		clear();
		if(bound_ && access_.mode()==keycore::ManagerMode::Secure){
			coordinator_.invalidate(); owner_.lock(); access_.stop();
		}
	}
	// 本体走査の直前・直後に1回ずつ呼び出す。競合時に他機能の捕捉を上書きしない。
	bool beforeScan(std::uint32_t now){
		if(armed_){ stop(); return false; }
		if(!current(true)){ return false; }
		const auto keys=gate_.beforeScan(now,true);
		if(!keys){ release(); return false; }
		board_.capture(keys); captured_=armed_=true; return true;
	}
	bool afterScan(std::uint32_t now){
		if(!armed_){ return false; }
		armed_=false;
		if(!current(false)){ return false; }
		LocalPhysicalSample sample{};
		const bool valid=board_.takeApproval(now,sample);
		const bool idle=board_.idle(now),remote=board_.remoteActive(now);
		if(!current(false)){ return false; }
		return gate_.afterScan(now,true,valid?&sample:nullptr,idle,remote);
	}
};
}

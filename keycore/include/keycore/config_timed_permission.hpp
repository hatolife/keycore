#pragma once
#include <cstdint>
namespace keycore {
struct ConfigPermissionContext {
	std::uint32_t usb=0, mode=0;
	bool eligible=false;
};
enum class ConfigSaveApproval : std::uint8_t { None, Waiting, Approved, Active };
// 物理操作による時間制限付き設定許可と、対象別の追加保存承認を分離する。
// 生物理操作の成立は信頼済み入力処理から一度だけ通知する。対象IDは上位の内部予約IDであり、ホスト指定値ではない。
// 本人認証・管理モードの適格性・入力停止・USB証拠・Flash排他は別途必須とする。
class ConfigTimedPermission {
	std::uint32_t sessionMs_, saveMs_;
	ConfigPermissionContext context_{};
	std::uint32_t since_=0,last_=0,saveSince_=0;
	std::uint64_t target_=0,lastTarget_=0;
	bool active_=false;
	ConfigSaveApproval save_=ConfigSaveApproval::None;
	void clearSave(){ save_=ConfigSaveApproval::None; target_=0; saveSince_=0; }
	bool validContext(const ConfigPermissionContext& c) const{ return c.eligible && c.usb && c.mode; }
public:
	explicit ConfigTimedPermission(std::uint32_t sessionMs=300000,std::uint32_t saveMs=30000):sessionMs_(sessionMs),saveMs_(saveMs){}
	ConfigTimedPermission(const ConfigTimedPermission&)=delete;
	ConfigTimedPermission& operator=(const ConfigTimedPermission&)=delete;
	static constexpr bool validDurations(std::uint32_t sessionMs,std::uint32_t saveMs){ return sessionMs>=1000u && sessionMs<=300000u && saveMs>=1000u && saveMs<=30000u && saveMs<=sessionMs; }
	bool valid() const{ return validDurations(sessionMs_,saveMs_); }
	// 設定更新でも消費済みの対象番号は再利用しない。
	bool configure(std::uint32_t sessionMs,std::uint32_t saveMs){ if(!validDurations(sessionMs,saveMs)){ return false; } reset(); sessionMs_=sessionMs; saveMs_=saveMs; return true; }
	void reset(){ active_=false; context_={}; since_=last_=0; clearSave(); }
	bool poll(const ConfigPermissionContext& c,std::uint32_t now){
		if(!active_){ return false; }
		if(!validContext(c) || c.usb!=context_.usb || c.mode!=context_.mode || now-last_>=0x80000000u || now-since_>=sessionMs_){ reset(); return false; }
		last_=now;
		if(save_!=ConfigSaveApproval::None && now-saveSince_>=saveMs_){ clearSave(); }
		return true;
	}
	// 同じ操作でセッションと追加保存承認の両方を発行しない。既存セッションの期限は延長しない。
	bool physicalGesture(const ConfigPermissionContext& c,std::uint32_t now){
		const bool wasActive=active_;
		if(poll(c,now)){
			if(save_!=ConfigSaveApproval::Waiting){ return false; }
			save_=ConfigSaveApproval::Approved; return true;
		}
		if(wasActive || !valid() || !validContext(c)){ return false; }
		context_=c; active_=true; since_=last_=now; return true;
	}
	// 新規保存予約を固定対象へ拘束する。使用済みIDは再起動まで再利用しない。
	bool requestSave(const ConfigPermissionContext& c,std::uint32_t now,std::uint64_t target){
		if(!poll(c,now) || save_!=ConfigSaveApproval::None || !target || target<=lastTarget_){ return false; }
		lastTarget_=target; target_=target; saveSince_=now; save_=ConfigSaveApproval::Waiting; return true;
	}
	bool claimSave(const ConfigPermissionContext& c,std::uint32_t now,std::uint64_t target){
		if(!poll(c,now) || save_!=ConfigSaveApproval::Approved){ return false; }
		if(target!=target_){ clearSave(); return false; }
		save_=ConfigSaveApproval::Active; return true;
	}
	// 分割保存の同一予約内でのみ再検査を許す。再検査によって期限を延長しない。
	bool allowsSave(const ConfigPermissionContext& c,std::uint32_t now,std::uint64_t target){
		if(!poll(c,now) || save_!=ConfigSaveApproval::Active){ return false; }
		if(target!=target_){ clearSave(); return false; }
		return true;
	}
	void finishSave(){ clearSave(); }
	ConfigSaveApproval saveState() const{ return save_; }
	std::uint32_t remaining(std::uint32_t now) const{ if(!active_ || now-since_>=sessionMs_){ return 0; } return sessionMs_-(now-since_); }
	std::uint32_t saveRemaining(std::uint32_t now) const{ const auto session=remaining(now); if(save_==ConfigSaveApproval::None || now-saveSince_>=saveMs_){ return 0; } const auto save=saveMs_-(now-saveSince_); if(save<session){ return save; } return session; }
};
}

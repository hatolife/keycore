#pragma once
#include "auth_keyboard.hpp"
#include <keycore/config_physical_controller.hpp>
#include <keycore/manager_access.hpp>

namespace sss44 {
// 設定に使えるのは左の物理位置だけ。右、論理Usage、FIDOのR3C0を含めない。
constexpr keycore::ConfigGestureSpec Entry{keycore::ConfigGestureKind::ChordHold,0x21,3000,150};
constexpr keycore::ConfigGestureSpec Edit{keycore::ConfigGestureKind::ChordHold,0x21000,3000,150};
constexpr std::uint32_t LocalMask=(1u<<Count)-1;
static_assert(!(Entry.keys&Edit.keys) && !((Entry.keys|Edit.keys)&ApprovalMask),"Separate gestures");
static_assert(keycore::ConfigGesture::validSpec(Entry,LocalMask) &&
	keycore::ConfigGesture::validSpec(Edit,LocalMask),"FG16 local chords");

// 単独の候補キーは判定窓内だけ保留。2個が揃ったら取消後も安定解放までは入力に戻さない。
class ChordCapture {
	std::uint32_t armed_=0,first_=0,since_=0,captured_=0;
public:
	void reset(){ armed_=first_=0; }
	void disconnect(){ reset(); captured_=0; }
	std::uint32_t sample(std::uint32_t now,const keycore::ConfigGestureSpec& spec,bool eligible,
		std::uint32_t raw,std::uint32_t stable,bool released){
		if(released){ captured_=0; first_=0; armed_=eligible?spec.keys:0; return 0; }
		if(captured_){ return captured_; }
		if(!eligible || armed_!=spec.keys || ((raw|stable)&~armed_)){ reset(); return 0; }
		if(!first_ && raw){ first_=raw; since_=now; }
		if(!first_){ return 0; }
		if((first_&~raw) || now-since_>spec.chordMs){ reset(); return 0; }
		if(raw==armed_){ captured_=armed_; reset(); return captured_; }
		return first_;
	}
};

class RamPermission {
	friend class SettingsAccess;
	static constexpr std::uint32_t WaitMs=30000;
	keycore::ManagerAccess access_{{true,false,false,keycore::ManagerTransport::ConfigHid}};
	keycore::ConfigGesture entry_{Entry,LocalMask};
	keycore::ConfigPhysicalController edit_{Edit,LocalMask};
	ChordCapture capture_;
	std::uint32_t usb_=0,began_=0;
	bool editing_=false;

	keycore::ConfigPermissionContext context() const{ return {usb_,access_.generation(),basic()}; }
	bool admit(keycore::ManagerOperation op) const{
		return access_.admit(op,{keycore::ManagerTransport::ConfigHid,false,false,editing_,false,access_.generation()});
	}
public:
	bool basic() const{ return access_.mode()==keycore::ManagerMode::Basic; }
	bool read() const{ return admit(keycore::ManagerOperation::ReadKeymap); }
	bool write() const{ return admit(keycore::ManagerOperation::ApplyKeymap); }
	std::uint32_t remaining(std::uint32_t now) const{
		if(editing_){ return edit_.remaining(now); }
		return basic() && now-began_<WaitMs?WaitMs-(now-began_):0;
	}
	void lock(){
		if(basic()){ access_.stop(); }
		entry_.reset(); edit_.reset(); capture_.reset(); editing_=false;
	}
	void connect(std::uint32_t usb){
		lock(); access_.connectionChanged(); usb_=usb; capture_.disconnect();
	}
	void poll(std::uint32_t now,bool trusted){
		if(!trusted || !usb_ || (basic() && !(editing_?edit_.poll(context(),now):now-began_<WaitMs))){ lock(); }
	}
	std::uint32_t scan(const Scanner& local,std::uint32_t now,bool trusted,bool quiet){
		poll(now,trusted);
		std::uint32_t raw=0,stable=0;
		for(std::size_t i=0;i<Count;++i){
			if(local.raw(i)){ raw|=1u<<i; }
			if(local.keys()[i]){ stable|=1u<<i; }
		}
		const auto& spec=basic()?Edit:Entry;
#if defined(KEYCORE_FG16_HISTORY_EVALUATION) && KEYCORE_FG16_HISTORY_EVALUATION
		// 0128の模擬保存の待機中だけ、編集とは別に新しい物理操作を走査する。
		const bool eligible=trusted && usb_ && quiet &&
			(!editing_ || edit_.saveState()==keycore::ConfigSaveApproval::Waiting);
#else
		const bool eligible=trusted && usb_ && quiet && !editing_;
#endif
		const auto suppress=capture_.sample(now,spec,eligible,raw,stable,local.released());
		// 出力済みの押下や操作中の設定変更から権限を発行しない。
		if(!eligible || ((raw|stable)&~suppress)){ entry_.reset(); edit_.interruptGesture(); }
		else if(!basic()){
			if(entry_.sample(usb_,true,raw,stable,now) && access_.select(keycore::ManagerMode::Basic,true)){
				began_=now; entry_.reset(); edit_.reset();
			}
		}else if(edit_.sample(context(),raw,stable,now)){
			editing_=true;
		}
		return suppress;
	}
};
}

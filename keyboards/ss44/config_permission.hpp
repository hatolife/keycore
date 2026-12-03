#pragma once
#include <feature.hpp>
namespace ss44 {
// ボードの専用GPIOからのみ生成する。遠隔フレーム・HID・キーマップから生成しない。
enum class ConfigPinState { Unavailable, Released, Pressed };
class ConfigPermission {
	keycore::SettingGate gate_;
	std::uint32_t generation_=0, lastSample_=0;
	bool sampled_=false;
public:
	void reset(){ gate_.reset(); sampled_=false; }
	// 書込み直前の検査では許可を生成・延長せず、失効時は新しい物理操作を要求する。
	bool check(std::uint32_t generation,bool connected,bool authIdle,ConfigPinState pin,std::uint32_t now){
		if(!connected || !authIdle || !sampled_ || generation!=generation_ || now-lastSample_>5u || pin!=ConfigPinState::Pressed || !gate_.allowed(true)){ reset(); return false; }
		return true;
	}
	// 許可の継続には接続・認証停止・所有確認済みGPIOと連続する実測値が必要。
	bool sample(std::uint32_t generation,bool connected,bool authIdle,ConfigPinState pin,std::uint32_t now){
		if(!connected || !authIdle || (pin!=ConfigPinState::Released && pin!=ConfigPinState::Pressed)){ reset(); return false; }
		if(!sampled_ || generation!=generation_ || now-lastSample_>5u){ reset(); }
		generation_=generation; lastSample_=now; sampled_=true;
		const bool pressed=pin==ConfigPinState::Pressed;
		gate_.sample(pressed,now); return gate_.allowed(pressed);
	}
};
}

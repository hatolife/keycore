#pragma once
#include "reserved_port.hpp"
namespace keycore {
// 分割保存専用。1排他区間の物理操作は1回だけとし、CポートがIRQ停止中に最終判定する。
// checkは信頼済みのボード処理とし、USB証拠・物理許可・入力停止・世代・期限を再検査する。
class StagedRp2040FlashPort : public Rp2040FlashPort {
	bool (*const check_)(void);
public:
	explicit StagedRp2040FlashPort(bool (*check)(void)):check_(check){}
	bool erase(std::size_t off,std::size_t size){ return check_ && keycore_flash_arm_write(check_) && Rp2040FlashPort::erase(off,size); }
	bool program(std::size_t off,const std::uint8_t* in,std::size_t size){ return check_ && keycore_flash_arm_write(check_) && Rp2040FlashPort::program(off,in,size); }
};
}

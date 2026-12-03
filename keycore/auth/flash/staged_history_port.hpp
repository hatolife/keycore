#pragma once
#include "staged_reserved_port.hpp"
#include <history_rp2040_layout.hpp>
namespace keycore {
// 24KiB候補のCポート以外ではlayout検査が失敗し、保存を開始できない。
class StagedRp2040HistoryPort : public StagedRp2040FlashPort {
public:
	explicit StagedRp2040HistoryPort(bool (*check)(void)):StagedRp2040FlashPort(check){}
	std::size_t capacity(){ return evidence().capacity; }
	bool layouts(FlashLayout& old,FlashLayout& next){ return rp2040HistoryLayout(evidence(),old,next); }
};
// 48KiB配置証拠とCポートの設定が一致するときだけ利用する。
class StagedRp2040History48Port : public StagedRp2040FlashPort {
public:
	explicit StagedRp2040History48Port(bool (*check)(void)):StagedRp2040FlashPort(check){}
	std::size_t capacity(){ return evidence().capacity; }
	bool layouts(FlashLayout& old,FlashLayout& next){ return rp2040History48Layout(evidence(),old,next); }
};
}

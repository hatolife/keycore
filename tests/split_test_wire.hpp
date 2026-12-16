#pragma once
#include <cstddef>
#include <cstdint>
#include <deque>
// 半二重・相互排他・欠損を再現するホスト試験専用ポート。CHECKは試験側で定義。
struct SplitTestWire {
	enum class ReadResult { Empty, Byte, Fault };
	SplitTestWire* peer=nullptr;
	std::deque<std::uint8_t> rx;
	std::size_t remaining=0;
	bool sending=false, blocked=false, complete=true, fault=false, disconnected=false;
	unsigned starts=0, aborts=0;
	bool beginTx(std::size_t n){ if(blocked || sending || !rx.empty()){ return false; } CHECK(!peer->sending); sending=true; remaining=n; ++starts; return true; }
	bool write(std::uint8_t v){ if(blocked || !sending || !remaining){ return false; } --remaining; if(!disconnected){ peer->rx.push_back(v); } return true; }
	bool drained(){ if(!sending || remaining || !complete){ return false; } sending=false; return true; }
	void abort(){ ++aborts; sending=false; remaining=0; rx.clear(); }
	ReadResult read(std::uint8_t& v){ if(fault){ fault=false; rx.clear(); return ReadResult::Fault; } if(rx.empty()){ return ReadResult::Empty; } v=rx.front(); rx.pop_front(); return ReadResult::Byte; }
};

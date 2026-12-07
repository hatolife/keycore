#pragma once
#include <cstdint>
#include <cstddef>
namespace keycore {
struct Event { std::size_t key; bool down; std::uint32_t ms; bool cancel=false; };
// 取消は押下や短押し確定を生成せず、対象範囲の保留・押下状態だけを破棄する。
template<class Emit> void cancelInputRange(std::size_t total,std::size_t first,std::size_t count,std::uint32_t now,Emit emit){
	if(first>=total){ return; }
	if(count>total-first){ count=total-first; }
	for(std::size_t i=0;i<count;++i){ emit(Event{first+i,false,now,true}); }
}
// 論理出力には物理キーIDや承認情報を含めない。
struct Action { std::uint8_t usage=0, mods=0, layer=0; bool dual=false, transparent=false; };
inline Action key(std::uint8_t usage, std::uint8_t mods=0){ Action a; a.usage=usage; a.mods=mods; return a; }
inline Action transparent(){ Action a; a.transparent=true; return a; }
// 追加モジュールには論理出力元スロットを通知し、従来の2引数出力も維持する。
namespace input_detail {
template<class Emit> auto emitSlot(Emit& emit,std::size_t slot,Action a,bool down,int)->decltype(emit(slot,a,down),void()){ emit(slot,a,down); }
template<class Emit> void emitSlot(Emit& emit,std::size_t,Action a,bool down,long){ emit(a,down); }
}
template<class Emit> void emitLogicalSlot(Emit& emit,std::size_t slot,Action a,bool down){ input_detail::emitSlot(emit,slot,a,down,0); }
}

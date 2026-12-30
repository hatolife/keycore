#pragma once
#ifndef SS44_TAP_DANCE_PREVIEW
#error SS44 history runtime requires Tap Dance configuration support
#endif
#include "runtime.hpp"
#include <history_runtime_codec.hpp>
namespace ss44 {
template<class MasterType>
using HistoryRuntimeAdapter=keycore::HistoryRuntimeCodec<MasterType,BoardId,KeyCount,Layers,DanceCapacity>;
using HistoryRuntime=HistoryRuntimeAdapter<Master>;
}

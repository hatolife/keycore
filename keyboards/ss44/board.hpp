#pragma once
#include <array>
#include <cstddef>
#include <cstdint>
namespace ss44 {
constexpr std::uint32_t BoardId=0x53533434u;
constexpr std::size_t KeysPerSide=22, KeyCount=44, Layers=5, Rows=4, Cols=6;
constexpr std::array<unsigned,Rows> RowPins{{28,27,26,15}};
constexpr std::array<unsigned,Cols> ColPins{{5,4,3,2,1,0}};
constexpr unsigned SplitPin=29;
// 明示承認版の既定候補。左親指行の両端を物理IDで指定する。
constexpr std::uint32_t ConfigAllowedKeys=0xffffffffu>>(32-KeysPerSide);
constexpr std::uint32_t ConfigApprovalKeys=(1u<<18)|(1u<<21);
// Basic開始ジェスチャーは編集・保存の承認設定から独立させる。
constexpr std::uint32_t ConfigEntryKeys=(1u<<18)|(1u<<21);
// COL2ROWの物理セルを行優先のキーIDへ変換する。親指行の2セルは存在しない。
constexpr std::size_t Absent=KeysPerSide;
constexpr std::array<std::size_t,Rows*Cols> MatrixMap{{0,1,2,3,4,5,6,7,8,9,10,11,12,13,14,15,16,17,18,19,20,21,Absent,Absent}};
}

#pragma once
#include <cstdint>
// QEMUの終了通知だけを使う。ゲストからファイルやコマンドを操作しない。
[[noreturn]] static inline void finish(std::uint32_t status){
	std::uint32_t data[]={0x20026,status};
	asm volatile("mov r0, #32\n mov r1, %0\n bkpt 0xab"::"r"(data):"r0","r1","memory");
	while(true){}
}

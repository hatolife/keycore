#pragma once
#include <cstdint>

namespace {
using Word=std::uint32_t;
// ホストへの通知は固定の項目名と使用量だけに限定する。
void report(const char* label,Word value){
	char buf[60]{};
	auto* out=buf;
	while(*label){ *out++=*label++; }
	*out++='=';
	Word div=1000000000;
	while(div>1 && div>value){ div/=10; }
	do { *out++=static_cast<char>('0'+value/div); value%=div; div/=10; }while(div);
	*out++='\n';
	asm volatile("mov r0,#4\n mov r1,%0\n bkpt 0xab"::"r"(buf):"r0","r1","memory");
}
}

// 0133。AN505で両バンクのMSPLIMを独立に実行検査する。機器・秘密・外部接続は使わない。
#include "../cmse/exit.hpp"
#include "../arm_common/report.hpp"
extern "C" const std::uint8_t __trial[];
namespace {
Word trial(){ return reinterpret_cast<Word>(__trial); }
volatile Word& reg(Word addr){ return *reinterpret_cast<volatile Word*>(addr); }
#if __ARM_FEATURE_CMSE & 2
constexpr Word top=0x30008000,bottom=top-16384,bank=2;
#else
constexpr Word top=0x80040000,bottom=top-8192,bank=3;
#endif
constexpr Word marker=0x4b435354;
volatile Word armed;
void fault(){ finish(100); }
void overflow(){
	if(trial()!=bank || armed!=marker || reg(0xe000ed28)!=(1u<<20) || reg(bottom-4)!=marker){ finish(101); }
	report("split_overflow",bank);
	finish(0);
}
void exercise(){
	Word sp,low;
	asm volatile("mrs %0,msp":"=r"(sp));
	asm volatile("mrs %0,msplim":"=r"(low));
	if(sp>top || sp<=bottom+256 || low!=bottom){ finish(102); }
	reg(0xe000ed24)|=1u<<18;
	reg(bottom-4)=marker;
	asm volatile("dsb\n isb\n mov r3,sp\n mov sp,%0\n mov sp,r3"::"r"(low):"r3","memory");
	if(trial()==bank){
		armed=marker;
#if __ARM_FEATURE_CMSE & 2
		asm volatile("dsb\n isb\n sub.w sp,sp,#16384\n add.w sp,sp,#16384":::"memory");
#else
		asm volatile("dsb\n isb\n sub.w sp,sp,#8192\n add.w sp,sp,#8192":::"memory");
#endif
		finish(103);
	}
	if(reg(bottom-4)!=marker){ finish(104); }
}
}

#if __ARM_FEATURE_CMSE & 2
#include "../cmse/isolation.hpp"
extern "C" __attribute__((cmse_nonsecure_entry)) Word cross(){
	if(!cmse_nonsecure_caller()){ finish(105); }
	Word ns;
	asm volatile("mrs %0,msp_ns":"=r"(ns));
	if(ns>0x80040000 || ns<=0x8003e000){ finish(106); }
	exercise();
	return marker;
}
extern "C" __attribute__((naked)) void reset(){
	asm volatile("ldr r0,=0x30004000\n msr msplim,r0\n isb\n b start_secure");
}
extern "C" void deep_check(){
	checkStacks(true);
	finish(107);
}
extern "C" __attribute__((naked,noreturn)) void consume(){
	asm volatile("sub.w sp,sp,#2048\n b deep_check");
}
extern "C" void start_secure(){
	reg(0xe000ed88)=0x00f00000;
	reg(0x50080014)=1;
	installIsolation();
	reg(0xe002ed08)=0x80000000;
	prepareStacks();
	report("split_trial",trial());
	// 実際の両下限の消失、起動処理による過大消費を検査する。
	if(trial()==4){ asm volatile("msr msplim,%0\n isb"::"r"(0):"memory"); }
	if(trial()==5){ asm volatile("msr msplim_ns,%0\n isb"::"r"(0):"memory"); }
	if(trial()==6){ consume(); }
	checkStacks(true);
	if(trial()>3){ finish(108); }
	typedef Word (*Entry)() __attribute__((cmse_nonsecure_call));
	const auto enter=reinterpret_cast<Entry>(reg(0x80000004)&~1u);
	if(enter()!=marker || trial()!=1 || reg(bottom-4)!=marker || reg(0x8003dffc)!=marker){ finish(109); }
	checkStacks(false);
	report("split_overflow",0);
	finish(0);
}
#else
extern "C" Word cross();
extern "C" Word start_ns(){
	exercise();
	return cross();
}
#endif
extern "C" __attribute__((section(".vectors"),used)) const std::uintptr_t vectors[]={
	top,
#if __ARM_FEATURE_CMSE & 2
	(std::uintptr_t)reset,
#else
	(std::uintptr_t)start_ns,
#endif
	(std::uintptr_t)fault,(std::uintptr_t)fault,(std::uintptr_t)fault,(std::uintptr_t)fault,
	(std::uintptr_t)overflow,(std::uintptr_t)fault};

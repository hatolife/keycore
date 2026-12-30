// 0133。元のELFから抽出したSDKの両コアの初期化経路をAN505の同じCPUで別々に実行する。
#include "../cmse/exit.hpp"
#include "../arm_common/report.hpp"

extern "C" void runtime_init();
extern "C" void multicore_launch_core1(void (*)());
extern "C" void core1_trampoline();
extern "C" void core1_wrapper();
extern "C" const std::uint8_t __trial[];
namespace {
constexpr Word Bottom=0x30000000,Boundary=Bottom+16384,Top=Boundary+16384;
volatile Word armed;
Word trial(){ return reinterpret_cast<Word>(__trial)-1; }
volatile Word& reg(Word addr){ return *reinterpret_cast<volatile Word*>(addr); }
Word limit(){
	Word n;
	asm volatile("mrs %0,msplim":"=r"(n));
	return n;
}
void fault(){ finish(100); }
void overflow(){
	if(armed!=0x4b435354 || !(trial()&1) || reg(0xe000ed28)!=(1u<<20)){ finish(101); }
	report("stack_fault",1);
	finish(0);
}
void entry(){ finish(102); }
// 下限と等しいSPは許容される。次に予約量を超える単一フレームを模擬する。
void test(unsigned core){
	const Word base=core?Bottom:Boundary;
	Word sp;
	asm volatile("mov %0,sp":"=r"(sp));
	if(trial()/2!=core || limit()!=base || sp<=base+256 || sp>=base+16384){ finish(103); }
	report("stack_core",core);
	asm volatile("mov r3,sp\n mov sp,%0\n mov sp,r3"::"r"(base):"r3","memory");
	if(trial()&1){
		armed=0x4b435354;
		asm volatile("dsb\n isb\n sub.w sp,sp,#16384\n add.w sp,sp,#16384":::"memory");
		finish(104);
	}
	report("stack_fault",0);
	finish(0);
}
}
extern "C" void guard0(){ test(0); }
extern "C" void guard1(){ test(1); }
// 実機のコア間FIFOとROMだけを置き換え、SDKが積んだ3語と実際のトランポリンを使う。
extern "C" void launch(Word trampoline,const Word* stack,Word vector){
	if(trampoline!=reinterpret_cast<Word>(core1_trampoline) || reinterpret_cast<Word>(stack)!=Boundary-12 ||
		stack[0]!=reinterpret_cast<Word>(entry) || stack[1]!=Bottom || stack[2]!=reinterpret_cast<Word>(core1_wrapper) ||
		vector!=reg(0xe000ed08)){ finish(105); }
	asm volatile("msr msp,%0\n bx %1"::"r"(stack),"r"(trampoline):"memory");
	__builtin_unreachable();
}
extern "C" void start(){
	armed=0;
	reg(0xe000ed24)|=1u<<18;
	asm volatile("dsb\n isb":::"memory");
	if(trial()>3 || limit()){ finish(106); }
	if(trial()>=2){ multicore_launch_core1(entry); }else{ runtime_init(); }
	finish(107);
}
extern "C" __attribute__((section(".vectors"),used)) const std::uintptr_t vectors[]={
	Top,(std::uintptr_t)start,(std::uintptr_t)fault,(std::uintptr_t)fault,(std::uintptr_t)fault,
	(std::uintptr_t)fault,(std::uintptr_t)overflow,(std::uintptr_t)fault};

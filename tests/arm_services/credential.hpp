#pragma once
// 0135。保管庫側が初期化した保護領域と割当プールを共有する。
#include "../cmse/exit.hpp"
#include "../arm_common/report.hpp"
#define CHECK(x) do { if(!(x)){ report("failed_check",__LINE__); finish(1); } }while(false)
#include "../element_cmse.hpp"
#include "../arm_scp03/trace_port.hpp"
#include "../../keycore/platform/rp2350/cmse_assertion.h"
#include "../../keycore/platform/rp2350/cmse_access.hpp"

extern "C" const std::uint8_t _binary_protected_bin_start[],_binary_protected_bin_end[];
namespace {
constexpr Word GenerateBytes=879,SignBytes=892;
alignas(Provision) Byte area[sizeof(Provision)];
Word scenario;
Word trial(){ return scenario; }
void metrics(Word bytes){
	report("cmse_trial",trial());
	report("cmse_i2c",bytes);
}
void enter(){
	// 受信・承認の試験番号は保護側で決める。通常側には公開応答と照合する条件だけを渡す。
	typedef Word (*Entry)(Word) __attribute__((cmse_nonsecure_call));
	const Word target=*reinterpret_cast<volatile Word*>(0x80000004);
	CHECK(target>=0x80000001 && target<0x80010000 && (target&1u));
	const auto entry=reinterpret_cast<Entry>(target&~1u);
	cmse_access::Window grant(cmse_access::Service::Fido);
	CHECK(grant && entry(0x100u+trial())==0x135u);
}
}

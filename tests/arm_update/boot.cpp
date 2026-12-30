#include "../cmse/exit.hpp"
#include "../arm_common/report.hpp"
#define CHECK(x) do { if(!(x)){ report("boot_failed",__LINE__); finish(1); } }while(false)
#include "../boot_medium.hpp"
#include <new>

extern "C" const std::uint8_t _binary_boot_bin_start[],_binary_boot_bin_end[];

namespace {
using namespace boot_test;
alignas(Rig) Byte buffer[sizeof(Rig)];
void exercise(const TestKey& key,Byte slot,unsigned mode){
	auto& rig=*new(buffer) Rig(key,slot);
	if(mode==0){ advance(rig); }
	if(mode==1){ fallback(rig); }
	if(mode==2){
		rig.prepare();
		rig.channel.cut=Channel::Cut::After;
		CHECK(rig.select().action==Action::Stop);
		rig.channel.cut=Channel::Cut::None;
		const auto choice=rig.select();
		CHECK(choice.action==Action::Current && choice.bank==rig.old().rom);
	}
	if(mode==3){
		rig.trial();
		rig.flash.cut=rig.flash.operations+2; rig.flash.partial=123;
		CHECK(!rig.act(Check::Confirm));
		rig.booting();
		const auto choice=rig.select();
		CHECK(choice.action==Action::Current && choice.bank==rig.old().rom);
	}
	rig.~Rig();
	mbedtls_platform_zeroize(buffer,sizeof(buffer));
}
}
// 実際の署名付き試験画像の起動不可と、合成した起動証拠による状態遷移を別々に確認する。
void testBoot(const keycore::rp2350::VerifiedRelease& evaluation){
	using namespace boot_test;
	CHECK(reinterpret_cast<Word>(_binary_boot_bin_end)-reinterpret_cast<Word>(_binary_boot_bin_start)==32);
	auto p=profile();
	p.board=KEYCORE_UPDATE_BOARD; p.role=static_cast<Pico2Role>(KEYCORE_UPDATE_ROLE);
	BootInspection proof{Result::Verified,p.board,p.role,p.layout,
		{evaluation.firmware.image,evaluation.firmware.version,25,1},evaluation.firmware.keyMask,evaluation};
	BootReceipt out;
	CHECK(p.valid() && !evaluation.firmware.rollback && !proof.read(p,1,{23,72},out));
	TestKey key;
	std::copy_n(_binary_boot_bin_start,key.size(),key.begin());
	for(Byte slot:{0,1}){
		for(unsigned mode=0;mode<4;++mode){ exercise(key,slot,mode); }
	}
	mbedtls_platform_zeroize(key.data(),key.size());
	report("journal_bytes",sizeof(Journal));
}

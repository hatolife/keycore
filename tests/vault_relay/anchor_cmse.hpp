#pragma once
// 試験用。通常側には経路、方向、サイズと専用領域に置いたTLS通信だけを渡す。
// この呼出し自体の停止を検出して独立に復旧させる監視元は別途必要。
namespace {
Word trips,inside;
bool inStep=false;
Word transit(Word slot,bool sending,Word count,Byte* buffer){
	constexpr Word address=0x80020400,size=512;
	REQUIRE((slot==1 || slot==2) && count && count<=(sending?size:126u));
	typedef Word (*Callback)(Word,Word,Word) __attribute__((cmse_nonsecure_call));
	const auto target=reg(0x80000034);
	REQUIRE(target>=0x80000001 && target<0x80010000 && (target&1u));
	const auto transfer=reinterpret_cast<Callback>(target&~1u);
	auto checked=[](){
		return static_cast<volatile Byte*>(cmse_check_address_range(reinterpret_cast<void*>(address),
			size,CMSE_NONSECURE|CMSE_MPU_READWRITE));
	};
	auto* shared=checked();
	REQUIRE(shared);
	for(Word i=0;i<size;++i){ shared[i]=sending && i<count?buffer[i]:0; }
	++trips;
	if(inStep){ ++inside; }
	const Word n=transfer(slot,sending?1:0,count);
	shared=checked();
	if(!shared || n>count || (sending && n!=count)){ return 0; }
	if(!sending){ for(Word i=0;i<n;++i){ buffer[i]=shared[i]; } }
	for(Word i=0;i<size;++i){ shared[i]=0; }
	return n;
}
}

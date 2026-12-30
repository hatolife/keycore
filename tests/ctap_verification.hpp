#pragma once
// 本人確認情報が操作・接続・用途に結び付き、1回で消費されることを検査する。
template<class Proof,class Command> void verify(Command& cmd,const SecretBuffer<32>& token,Byte permission){
	using namespace keycore::rp2350;
	using Word=std::uint32_t;
	constexpr unsigned cases=30;
	for(unsigned i=0;i<cases;++i){
		CtapOperation op{{{1}},{{2}},13,5,12,3,1000,cmd.command(),true};
		Word now=1500;
		if(i==1){ op.start=UINT32_MAX-25; now=30; }
		if(i==2){ op.channel=0; }
		if(i==3){ op.channel=UINT32_MAX; }
		if(i==4){ op.serial=0; }
		if(i==5){ op.device={}; }
		if(i==6){ op.key={}; }
		if(i==7){ op.usb=0; }
		if(i==8){ op.generation=0; }
		if(i==9){ op.command[1]^=1; }
		Proof proof;
		proof.operation=op; proof.issued=op.start-50; proof.duration=551;
		proof.rp=cmd.rp(); proof.verified=true; proof.permissions=permission;
		std::copy_n(token.data(),token.size(),proof.token.data());
		switch(i){
		case 10: ++op.serial; break;
		case 11: ++op.usb; break;
		case 12: ++op.channel; break;
		case 13: ++op.generation; break;
		case 14: ++op.device[0]; break;
		case 15: ++op.key[0]; break;
		case 16: op.requireUv=false; break;
		case 17: ++op.start; break;
		case 18: proof.token.data()[17]^=1; break;
		case 19: ++proof.rp[5]; break;
		case 20: proof.verified=false; break;
		case 21: proof.permissions=permission==1?2:1; break;
		case 22: proof.permissions=3; break;
		case 23: proof.duration=0; break;
		case 24: proof.duration=30001; break;
		case 25: ++now; break;
		case 26: proof.issued=now+1; break;
		case 27: now=op.start+30000; proof.issued=now; break;
		case 28: now=op.start-1; break;
		case 29: proof.discard(); break;
		}
		CHECK(proof.take(cmd,op,now)==(i<2));
		CHECK(std::all_of(proof.token.data(),proof.token.data()+32,[](Byte x){ return !x; }));
		std::copy_n(token.data(),token.size(),proof.token.data());
		CHECK(!proof.take(cmd,op,now));
	}
	std::cout<<"One-use verification: 2 accepted including tick wrap, 28 refusals, token wiping and replay PASS\n";
}

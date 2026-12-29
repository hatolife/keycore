#include "../keycore/platform/rp2350/pico2_update.hpp"
#ifdef KEYCORE_ARM_LINK_PROBE
#include "arm_verifier_stubs.hpp"
extern "C" bool keycore_check_update(const std::uint8_t* data,std::size_t size,
		const keycore::rp2350::Pico2Target& target,const keycore::rp2350::Pico2Release& release,
		keycore::rp2350::Pico2Verified& out){
	return keycore::rp2350::Pico2Update::verify(data,size,target,release,out);
}
#else
#include <cstdlib>
#include <fstream>
#include <iostream>
#include <iterator>
#include <string>
#include <vector>

namespace {
using namespace keycore::rp2350;
using Bytes=std::vector<std::uint8_t>;
#define CHECK(x) do { if(!(x)){ std::cerr<<__LINE__<<": "<<#x<<'\n'; std::exit(1); } }while(false)
Bytes read(const char* path){
	std::ifstream file(path,std::ios::binary);
	CHECK(file.good());
	return {std::istreambuf_iterator<char>(file),std::istreambuf_iterator<char>()};
}
FirmwareDigest hash(const char* path){
	const auto bytes=read(path);
	CHECK(bytes.size()==32);
	FirmwareDigest h; std::copy(bytes.begin(),bytes.end(),h.begin()); return h;
}
struct Case {
	Bytes data=read("next.bin");
	Pico2Release release{0x50494332,Pico2Role::Minimal,0x90011,hash("unsigned.sha"),hash("next-key.sha")};
	Pico2Target target{release.board,release.role,0x90010,{{hash("old-key.sha"),release.signingKey}},3,0};
	Pico2Verified out{};
	bool verify(const std::uint8_t* p,std::size_t n){
		out.image.fill(0xff); out.version=99; out.keyMask=7;
		const bool ok=Pico2Update::verify(p,n,target,release,out);
		if(!ok){ CHECK(out.image==FirmwareDigest{} && !out.version && !out.keyMask); }
		return ok;
	}
	bool verify(){ return verify(data.data(),data.size()); }
	void mutations(){
		CHECK(!verify(nullptr,data.size()) && !verify(data.data(),SIZE_MAX) && !verify(data.data(),1048577));
		const auto n=data.size();
		for(std::size_t i=0;i<5000;++i){ CHECK(!verify(data.data(),i)); }
		for(std::size_t i=n-300;i<n;++i){ CHECK(!verify(data.data(),i)); }
		auto change=[&](std::size_t i){ data[i]^=1; CHECK(!verify()); data[i]^=1; };
		for(std::size_t i=0;i<8;++i){ change(i); }
		for(std::size_t i=0x138;i<0x154;++i){ change(i); }
		for(std::size_t i=4096;i<n-516;i+=4096){ change(i); }
		for(std::size_t i=n-516;i<n;++i){ change(i); }
		data.resize(n+4); CHECK(!verify()); data.resize(n);
		CHECK(verify());
	}
	void trust(){
		const auto t=target; const auto r=release;
		CHECK(verify() && out.keyMask==2 && out.image==hash("next.sha") && out.version==release.version);
		for(unsigned i=0;i<22;++i){
			switch(i){
			case 0: ++release.board; break;
			case 1: ++target.board; release.board=target.board; break;
			case 2: release.role=target.role==Pico2Role::Integrated?Pico2Role::Minimal:Pico2Role::Integrated; break;
			case 3: release.role=target.role=static_cast<Pico2Role>(4); break;
			case 4: --release.version; break;
			case 5: ++release.version; break;
			case 6: release.unsignedImage[0]^=1; break;
			case 7: release.signingKey=target.keys[0]; break;
			case 8: target.enabled=1; break;
			case 9: target.revoked=2; break;
			case 10: target.enabled=0x13; break;
			case 11: target.keys[0]=target.keys[1]; target.revoked=1; break;
			case 12: target.keys[1]={}; break;
			case 13: target.keys[0]={}; break;
			case 14: target.installedVersion=0; break;
			case 15: target.installedVersion=release.version; break;
			case 16: target.installedVersion=UINT32_MAX; break;
			case 17: target.revoked=0x80; break;
			case 18: release.role=target.role=static_cast<Pico2Role>(0); break;
			case 19: release.board=target.board=t.board==0x50494332?0x46473136:0x50494332; break;
			case 20: release.role=target.role=t.board==0x50494332?Pico2Role::Sss44Left:Pico2Role::Integrated; break;
			case 21:
				// 正しい組合せでも別機種の署名済み本体を拒否する。
				release.board=target.board=t.board==0x50494332?0x46473136:0x50494332;
				release.role=target.role=t.board==0x50494332?Pico2Role::Sss44Left:Pico2Role::Integrated;
				break;
			}
			CHECK(!verify());
			target=t; release=r;
		}
		// 旧鍵による署名は移行期間のみ有効。組込み公開鍵自身を信頼しない。
		const auto good=data;
		data=read("old.bin");
		CHECK(!verify()); release.signingKey=target.keys[0];
		CHECK(verify() && out.keyMask==1);
		target.revoked=1; CHECK(!verify());
		data=good; release=r; CHECK(verify());
		data=read("untrusted.bin"); CHECK(!verify());
		data=read("earlier.bin"); release.version=0x9000f; CHECK(!verify());
		target.installedVersion=0x9000e; CHECK(verify());
		target=t; release=r; data=read("no-clear.bin"); CHECK(!verify());
		data=read("unsigned.bin"); CHECK(!verify());
		data=read("altered.bin"); CHECK(!verify());
		data=good;
	}
};
}
int main(int argc,char** argv){
	Case test; CHECK(argc==2);
	if(std::string(argv[1])=="sss44-left"){
		test.target.board=test.release.board=0x46473136;
		test.target.role=test.release.role=Pico2Role::Sss44Left;
	}else if(std::string(argv[1])=="integrated"){
		test.target.role=test.release.role=Pico2Role::Integrated;
	}else{ CHECK(std::string(argv[1])=="minimal"); }
	test.trust(); test.mutations();
	std::cout<<"RP2350 signed update "<<argv[1]<<" PASS\n";
}
#endif

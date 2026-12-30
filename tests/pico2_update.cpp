#include "../keycore/platform/rp2350/release_manifest.hpp"
#ifdef KEYCORE_ARM_LINK_PROBE
#include "arm_verifier_stubs.hpp"
extern "C" bool keycore_check_update(const std::uint8_t* data,std::size_t size,
		const keycore::rp2350::Pico2Target& target,const keycore::rp2350::Pico2Release& release,
		keycore::rp2350::Pico2Verified& out){
	return keycore::rp2350::Pico2Update::verify(data,size,target,release,out);
}
extern "C" bool keycore_check_manifest(const std::uint8_t* data,std::size_t size,
		const std::uint8_t* manifest,std::size_t length,const keycore::rp2350::Pico2Target& target,
		const keycore::rp2350::ReleaseAuthority& key,keycore::rp2350::VerifiedRelease& out){
	return keycore::rp2350::ReleaseManifest::verify(data,size,manifest,length,target,key,out);
}
extern "C" bool keycore_check_installed(const std::uint8_t* data,std::size_t size,
		const std::uint8_t* manifest,std::size_t length,const keycore::rp2350::Pico2Target& target,
		const keycore::rp2350::ReleaseAuthority& key,const keycore::rp2350::VerifiedRelease& approved){
	return keycore::rp2350::ReleaseManifest::recheckInstalled(data,size,manifest,length,target,key,approved);
}
#else
#include <cstdlib>
#include <fstream>
#include <iostream>
#include <iterator>
#include <string>
#include <vector>

#define CHECK(x) do { if(!(x)){ std::cerr<<__LINE__<<": "<<#x<<'\n'; std::exit(1); } }while(false)
#include "signed_rollback.hpp"
namespace {
using namespace keycore::rp2350;
using Bytes=std::vector<std::uint8_t>;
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
	void manifests(){
		using M=ReleaseManifest;
		const auto initial=target;
		auto packet=read("approved.kcrm");
		auto issuer=read("issuer.point");
		ReleaseAuthority a;
		CHECK(packet.size()==M::Size && issuer.size()==a.point.size());
		std::copy(issuer.begin(),issuer.end(),a.point.begin());
		a.generation=4; a.acceptedSequence=37; a.enabled=true;
		const auto registered=a;
		VerifiedRelease result;
		auto check=[&](const std::uint8_t* bytes,std::size_t length){
			result.statement.fill(1); result.firmware.version=1; result.sequence=2;
			const bool ok=M::verify(data.data(),data.size(),bytes,length,target,a,result);
			if(!ok){ CHECK(result==VerifiedRelease{}); }
			return ok;
		};
		auto valid=[&](){ return check(packet.data(),packet.size()); };
		auto other=[&](const char* name){
			const auto candidate=read(name);
			return check(candidate.data(),candidate.size());
		};
		CHECK(valid() && result.statement==hash("statement.sha") && result.sequence==38 && result.generation==4 &&
			result.firmware.keyMask==2 && result.firmware.version==release.version && result.firmware.image==hash("next.sha"));
		const auto approved=result;
		// 評価画像はROM用の巻戻し防止版を持たない。外側への版の書足しも受理しない。
		CHECK(!approved.firmware.rollback && !approved.firmware.rollbackBits);
		target.floor={23,48};
		CHECK(!valid());
		target=initial;
		target.installedVersion=approved.firmware.version;
		a.acceptedSequence=approved.sequence;
		CHECK(!M::recheckInstalled(data.data(),data.size(),packet.data(),packet.size(),target,a,approved));
		target=initial; a=registered;
		BootProfile policy{{{{1}},{{2}},1,0x4b43424a,keycore::AnchorPurpose::Firmware},{{3}},target.board,target.role,72};
		BootInspection proof{BootInspection::Result::Verified,target.board,target.role,policy.layout,
			{approved.firmware.image,approved.firmware.version,0,1},approved.firmware.keyMask,approved};
		BootReceipt record;
		CHECK(policy.valid() && !proof.read(policy,1,{23,72},record));
		proof.rom.rollback=25;
		CHECK(!proof.read(policy,1,{23,72},record));
		auto different=approved;
		different.firmware.rollback=25;
		CHECK(!M::recheck(data.data(),data.size(),packet.data(),packet.size(),target,a,different));
		auto recheck=[&](){ return M::recheck(data.data(),data.size(),packet.data(),packet.size(),target,a,approved); };
		CHECK(recheck());
		CHECK(!check(nullptr,M::Size) && !check(packet.data(),SIZE_MAX));
		for(std::size_t i=0;i<packet.size();++i){
			CHECK(!check(packet.data(),i));
			packet[i]^=1; CHECK(!valid()); packet[i]^=1;
		}
		packet.push_back(0); CHECK(!valid()); packet.pop_back();
		CHECK(!M::verify(nullptr,data.size(),packet.data(),M::Size,target,a,result));
		CHECK(!M::verify(data.data(),SIZE_MAX,packet.data(),M::Size,target,a,result));
		CHECK(!other("stale.kcrm") && !other("unset.kcrm") && !other("other-authority.kcrm"));
		for(unsigned i:{0,15,16,20,21,24,28,32,40,72,104}){
			CHECK(!other(("changed-"+std::to_string(i)+".kcrm").c_str()));
		}
		for(unsigned i=0;i<10;++i){
			switch(i){
			case 0:a.point.fill(0); break;
			case 1:a.point[7]^=1; break;
			case 2:a.enabled=false; break;
			case 3:a.revoked=true; break;
			case 4:++a.generation; break;
			case 5:a.acceptedSequence=approved.sequence; break;
			case 6:a.acceptedSequence=UINT32_MAX; break;
			case 7:target.revoked=2; break;
			case 8:target.installedVersion=release.version; break;
			case 9:target.role=target.role==Pico2Role::Integrated?Pico2Role::Minimal:Pico2Role::Integrated; break;
			}
			CHECK(!valid() && !recheck());
			a=registered; target=initial;
		}
		const auto accepted=packet;
		packet=read("later.kcrm");
		CHECK(valid() && result.sequence==39 && !recheck());
		packet=read("rotated.kcrm");
		CHECK(!valid());
		issuer=read("replacement.point");
		CHECK(issuer.size()==a.point.size());
		std::copy(issuer.begin(),issuer.end(),a.point.begin());
		CHECK(!valid()); ++a.generation;
		CHECK(valid() && !recheck());
		a=registered; packet=accepted;
		const auto good=data;
		data=read("altered.bin"); CHECK(!valid() && !recheck());
		data=read("untrusted.bin"); CHECK(!other("foreign-firmware.kcrm"));
		data=read("no-clear.bin"); CHECK(!other("no-clear.kcrm"));
		data=read("old.bin"); CHECK(!valid());
		packet=read("previous.kcrm");
		CHECK(valid() && result.firmware.keyMask==1 && !recheck());
		target.revoked=1; CHECK(!valid());
		packet=accepted; data=good; target=initial;
		CHECK(recheck());
		Bytes simulated(Staging::Capacity+2,0x59);
		Transfer tx(simulated.data()+1,data.data(),data.size(),target,a);
		CHECK(tx.receive(packet.data(),approved));
		const auto steps=tx.operations;
		const auto calls=tx.checks;
		for(unsigned i:{0,15,16,20,21,24,28,32,72,104,136,199}){
			tx.reset();
			packet[i]^=1;
			CHECK(!tx.receive(packet.data(),approved) && !tx.operations);
			packet[i]^=1;
		}
		for(auto name:{"stale","other-role","unset","changed-16","changed-20","changed-72","other-authority","foreign-firmware"}){
			tx.reset();
			const auto refused=read((std::string(name)+".kcrm").c_str());
			CHECK(!tx.receive(refused.data(),approved) && !tx.operations);
		}
		// 機器の役割と署名者の指定が一致しても、本体の用途が異なれば拒否する。
		tx.reset();
		const auto otherPacket=read("other-role.kcrm");
		tx.target.role=otherRole(target.role);
		CHECK(!tx.receive(otherPacket.data(),approved) && tx.operations==steps && tx.observations==2);
		tx.target=target;
		// 署名済み目録だけでは本体を認証できない。全ページを読み戻した後に判別する。
		for(auto name:{"changed-40","changed-104"}){
			tx.reset();
			const auto invalid=read((std::string(name)+".kcrm").c_str());
			CHECK(!tx.receive(invalid.data(),approved) && tx.operations==steps && tx.observations==2);
		}
		for(auto fail:{Failure::Initial,Failure::Lease,Failure::Isolation,Failure::Erase,Failure::Write,
				Failure::NoView,Failure::Read,Failure::Extra,Failure::Flip,Failure::Tail,Failure::Disable,
				Failure::Revoke,Failure::Renumber,Failure::ChangedTarget,Failure::ChangeFloor,
				Failure::ChangeVersion,Failure::EarlierSequence,Failure::Final}){
			tx.reset(); tx.fail=fail;
			CHECK(!tx.receive(packet.data(),approved));
		}
		for(std::size_t i:{std::size_t(1),std::size_t(256),std::size_t(257),std::size_t(258),calls-2,calls-1,calls}){
			tx.reset(); tx.deny=i;
			CHECK(!tx.receive(packet.data(),approved) && tx.checks==i);
		}
		// 各消去・各ページの途中で停止。未完了の内容に依存せず最初からやり直す。
		for(std::size_t i=1;i<=steps;++i){
			tx.reset(); tx.cut=i;
			CHECK(!tx.receive(packet.data(),approved) && tx.operations==i);
		}
		tx.reset(); tx.fail=Failure::Reenter;
		CHECK(tx.receive(packet.data(),approved));
		CHECK(simulated.front()==0x59 && simulated.back()==0x59);
		std::cout<<"Staging: "<<steps<<" interrupted operations, cancellation, readback, retry PASS\n";
		std::cout<<"Independent manifest: 200 truncations, 200 changes, signed mismatches, key rotation and recheck PASS\n";
	}
	void binaryInfo(){
		// 値と参照先は入力画像から来る。ロード範囲外や重複参照もASan/UBSan下で試す。
		auto word=[&](std::size_t pos){
			std::uint32_t n=0;
			for(unsigned i=0;i<4;++i){ n|=std::uint32_t(data.at(pos+i))<<(i*8); }
			return n;
		};
		auto replace=[&](std::size_t pos,std::uint32_t changed){
			const auto before=word(pos);
			if(changed==before){ return; }
			for(unsigned i=0;i<4;++i){ data.at(pos+i)=std::uint8_t(changed>>(i*8)); }
			CHECK(!verify());
			for(unsigned i=0;i<4;++i){ data.at(pos+i)=std::uint8_t(before>>(i*8)); }
		};
		const auto base=0x10000000u,begin=word(0x128),end=word(0x12c);
		CHECK(begin>base+4096 && begin<end && end-base<data.size() && end-begin<=48);
		auto corrupt=[&](std::uint32_t pos){
			for(auto v:{0u,1u,base-1,base,base+4095,base+4096,begin-8,begin-4,begin-1,begin,end,UINT32_MAX}){
				replace(pos,v);
			}
		};
		for(auto off:{0x124u,0x128u,0x12cu,0x130u,0x134u,0x1b0u,0x1b4u,0x1b8u}){ corrupt(off); }
		unsigned count=0;
		for(auto i=begin-base;i<end-base;i+=4){
			const auto offset=word(i)-base;
			corrupt(i);
			if(word(offset+4)==0x02031c86 || word(offset+4)==0xb63cffbb){
				++count;
				corrupt(offset+8);
				replace(begin-base,word(i));
				replace(offset,0x50520005);
				const auto ptr=word(offset+8)-base;
				for(unsigned j=0;j<32;++j){
					const bool terminator=!data.at(ptr+j);
					data.at(ptr+j)^=1; CHECK(!verify()); data.at(ptr+j)^=1;
					if(terminator){ break; }
				}
			}
		}
		CHECK(count==2 && verify());
	}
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
		for(unsigned i=0;i<23;++i){
			switch(i){
			case 0: ++release.board; break;
			case 1: ++target.board; release.board=target.board; break;
			case 2: release.role=target.role==Pico2Role::Integrated?Pico2Role::Minimal:Pico2Role::Integrated; break;
			case 3: release.role=target.role=static_cast<Pico2Role>(5); break;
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
			case 22: release.role=target.role=otherRole(t.role); break;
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
	if(std::string(argv[1])=="sss44-ram"){
		test.target.board=test.release.board=0x46473136;
		test.target.role=test.release.role=Pico2Role::Sss44RamLeft;
	}else if(std::string(argv[1])=="sss44-left"){
		test.target.board=test.release.board=0x46473136;
		test.target.role=test.release.role=Pico2Role::Sss44Left;
	}else if(std::string(argv[1])=="integrated"){
		test.target.role=test.release.role=Pico2Role::Integrated;
	}else{ CHECK(std::string(argv[1])=="minimal"); }
	test.trust(); test.binaryInfo(); test.mutations(); test.manifests();
	// 通常のビルドでは有効な模擬署名・登録情報を揃えても試験形式を受理しない。
	const auto raw=read("rollback.mock");
	const rollback_test::Bundle trial(raw.data(),raw.size(),test.target.role);
	VerifiedRelease out;
	CHECK(!trial.next.verify(trial.device,trial.issuer,out));
	std::cout<<"RP2350 signed update "<<argv[1]<<" PASS\n";
}
#endif

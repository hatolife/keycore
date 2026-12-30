#pragma once
#include "release_manifest.hpp"

namespace keycore { namespace rp2350 {
// 0093。専用の一時領域を持つ場合の試作。ブート候補・実行領域・ユーザーデータを
// 一時領域に使わない。領域の物理的な分離と排他、同期完了後の読戻しは保護側の責任。
class FirmwareStaging {
	using Byte=std::uint8_t;
	using Manifest=ReleaseManifest;
	bool busy=false;
	struct Reset {
		bool& flag;
		~Reset(){ flag=false; }
	};
	static bool blank(const Byte* p,std::size_t n){
		return std::all_of(p,p+n,[](Byte b){ return b==0xff; });
	}
public:
	static constexpr std::size_t Capacity=1024*1024,Sector=4096,Page=256;
	using Block=std::array<Byte,Page>;
	FirmwareStaging()=default;
	FirmwareStaging(const FirmwareStaging&)=delete;
	FirmwareStaging& operator=(const FirmwareStaging&)=delete;

	// Secure側で直列に実行する。guardは同じ承認・接続・隔離を継続して観測する。
	// scratchは固定長の非実行領域のみを公開し、NS側には書込み先を選ばせない。
	template<class Scratch,class Source,class Guard>
	bool receive(Scratch& scratch,Source& source,Guard& guard,const Byte* manifest,std::size_t length,
			VerifiedRelease& out){
		out={};
		if(busy || !manifest || length!=Manifest::Size){ return false; }
		busy=true;
		Reset reset{busy};
		Manifest::Packet packet;
		std::copy_n(manifest,length,packet.begin());
		std::size_t size=0;
		Pico2Target target;
		ReleaseAuthority authority;
		Pico2Release release;
		VerifiedRelease expected;
		if(!guard.observe(target,authority) || !scratch.isolated(Capacity) ||
			!Manifest::authenticate(packet,target,authority,size,release,expected)){ return false; }
		// 目録を認証してから消去する。部分書込みや応答消失後は最初からやり直す。
		for(std::size_t off=0;off<Capacity;off+=Sector){
			if(!guard.valid() || !scratch.erase(off)){ return false; }
			const auto* p=scratch.view();
			if(!p || !blank(p+off,Sector)){ return false; }
		}
		Block page;
		for(std::size_t off=0;off<size;off+=Page){
			const auto bytes=std::min<std::size_t>(size-off,std::size_t(Page));
			if(!guard.valid() || !source.read(off,page,bytes)){ return false; }
			std::fill(page.begin()+bytes,page.end(),0xff);
			if(!guard.valid() || !scratch.program(off,page)){ return false; }
			const auto* p=scratch.view();
			if(!p || !std::equal(page.begin(),page.end(),p+off)){ return false; }
		}
		// 最後に現在の信頼設定で目録と本体を再検査。結果は起動許可や版確定に使えない。
		Pico2Target current;
		ReleaseAuthority issuer;
		if(!guard.valid() || !source.done(size) || !guard.observe(current,issuer) ||
			!scratch.isolated(Capacity) || current.installedVersion!=target.installedVersion ||
			current.floor.minimum!=target.floor.minimum || current.floor.bits!=target.floor.bits ||
			issuer.acceptedSequence!=authority.acceptedSequence){ return false; }
		const auto* image=scratch.view();
		if(!image || !blank(image+size,Capacity-size) ||
			!Manifest::recheck(image,size,packet.data(),packet.size(),current,issuer,expected) ||
			!guard.valid()){ return false; }
		out=expected;
		return true;
	}
};
} }

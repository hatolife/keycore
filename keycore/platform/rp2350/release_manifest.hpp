#pragma once
#include "pico2_update.hpp"

namespace keycore { namespace rp2350 {
// 配布者の公開点は製造・鍵交代時に独立して固定する。目録や受信画像から取得しない。
// 最新の世代・許可・失効と、対象機種・用途に対応する確定済み通番は保護側が保持する。
struct ReleaseAuthority {
	std::array<std::uint8_t,64> point{};
	std::uint32_t generation=0,acceptedSequence=0;
	bool enabled=false,revoked=false;
};

struct VerifiedRelease {
	Pico2Verified firmware{};
	FirmwareDigest statement{};
	std::uint32_t generation=0,sequence=0;
};
inline bool operator==(const VerifiedRelease& a,const VerifiedRelease& b){
	return a.firmware.image==b.firmware.image && a.firmware.version==b.firmware.version &&
		a.firmware.keyMask==b.firmware.keyMask && a.statement==b.statement &&
		a.generation==b.generation && a.sequence==b.sequence;
}

// 0093評価用。署名付き目録とROM用署名を両方要求する。ここでは起動やOTP更新を許可しない。
class ReleaseManifest {
	using Byte=std::uint8_t;
	static constexpr std::size_t Body=136;
public:
	static constexpr std::size_t Size=Body+64;
	static bool verify(const Byte* image,std::size_t size,const Byte* manifest,std::size_t length,
			const Pico2Target& target,const ReleaseAuthority& authority,VerifiedRelease& out){
		out={};
		if(!image || !size || size>1024*1024 || !manifest || length!=Size ||
			!authority.enabled || authority.revoked || !authority.generation ||
			authority.point==decltype(authority.point){}){ return false; }
		// 目録を一度だけ取り込む。画像と保護側の設定は検査中に変更できないことが前提。
		std::array<Byte,Size> packet;
		std::copy_n(manifest,Size,packet.begin());
		const Byte* p=packet.data();
		constexpr Byte prefix[]={'K','e','y','C','o','r','e',' ','R','P','2','3','5','0',0,1};
		const auto sequence=Pico2Update::word(p+36);
		if(!std::equal(prefix,prefix+sizeof(prefix),p) || Pico2Update::word(p+16)!=target.board ||
			Pico2Update::word(p+20)!=static_cast<Byte>(target.role) || Pico2Update::word(p+28)!=size ||
			Pico2Update::word(p+32)!=authority.generation || sequence<=authority.acceptedSequence){ return false; }
		FirmwareDigest statement{};
		if(mbedtls_sha256(p,Body,statement.data(),0) ||
			!Pico2Update::signature(MBEDTLS_ECP_DP_SECP256R1,authority.point.data(),p+Body,statement)){ return false; }
		Pico2Release release{target.board,target.role,Pico2Update::word(p+24),{},{}};
		std::copy_n(p+40,32,release.unsignedImage.begin());
		std::copy_n(p+72,32,release.signingKey.begin());
		Pico2Verified checked{};
		if(!Pico2Update::verify(image,size,target,release,checked) ||
			!std::equal(checked.image.begin(),checked.image.end(),p+104)){ return false; }
		out={checked,statement,authority.generation,sequence};
		return true;
	}

	// 書込み先からの再読出しにも全検査を適用し、許可した候補との入替えを拒否する。
	// 通番・現在版の確定前、同じ保護済みトランザクション内だけで使う。
	static bool recheck(const Byte* image,std::size_t size,const Byte* manifest,std::size_t length,
			const Pico2Target& target,const ReleaseAuthority& authority,const VerifiedRelease& approved){
		VerifiedRelease actual;
		return verify(image,size,manifest,length,target,authority,actual) && actual==approved;
	}
};
} }

#pragma once
#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <mbedtls/ecdsa.h>
#include <mbedtls/sha256.h>
#include "firmware_recovery.hpp"

namespace keycore { namespace rp2350 {
using FirmwareDigest=std::array<std::uint8_t,32>;
enum class Pico2Role:std::uint8_t { Minimal=1, Integrated=2, Sss44Left=3, Sss44RamLeft=4 };
constexpr bool firmwareTarget(std::uint32_t board,Pico2Role role){
	return (board==0x50494332 && (role==Pico2Role::Minimal || role==Pico2Role::Integrated)) ||
		(board==0x46473136 && (role==Pico2Role::Sss44Left || role==Pico2Role::Sss44RamLeft));
}
struct Pico2Release {
	// 検証済みの目録情報。外部から受け取ったデータの入口はReleaseManifestに限定する。
	std::uint32_t board=0;
	Pico2Role role{};
	std::uint32_t version=0;
	FirmwareDigest unsignedImage{};
	FirmwareDigest signingKey{};
	std::uint16_t rollback=0;
};
struct Pico2Target {
	std::uint32_t board=0;
	Pico2Role role{};
	std::uint32_t installedVersion=0;
	// 各スロットの公開鍵のSHA-256。全0は未登録。無効化が有効化に優先する。
	std::array<FirmwareDigest,4> keys{};
	std::uint8_t enabled=0, revoked=0;
	// 保護側で読み戻した版下限。空のままなら従来の版なし評価形式だけを検証する。
	RollbackFloor floor{};
};
struct Pico2Verified {
	FirmwareDigest image{};
	std::uint32_t version=0;
	std::uint8_t keyMask=0;
	// 署名対象に含まれるROMの巻戻し防止版と対応する総ビット数。版なし画像はともに0。
	std::uint16_t rollback=0,rollbackBits=0;
};

// 0093。0120・0126・0127の固定版ELFをpicotool 2.1.1で署名し、BINに変換した隔離試験用の形式に限定。
// 入力は検証中に交換・変更されない領域に置く。OTP、ROM関数、Flash書込みには接続しない。
class Pico2Update {
	friend class ReleaseManifest;
	using Byte=std::uint8_t;
	static constexpr std::uint32_t base=0x10000000, ram=0x20000000, top=0x20082000;
	static constexpr std::uint32_t first=0x138, marker=0xffffded3, end=0xab123579;
#ifdef KEYCORE_TEST_ROLLBACK
#if defined(PICO_RP2350) || defined(PICO_ON_DEVICE)
#error Test-only format must not be used on a device
#endif
	// 合成した非実行データ。ブートROMの開始印も有効なOTP行も使わない。
	static constexpr std::uint32_t imageMarker=0x5453434b,row0=0xf100,row1=0xf103;
#else
	// SDK 2.1.1 の DEFAULT_BOOT_VERSION0/1。入力から参照先を選ばせない。
	static constexpr std::uint32_t imageMarker=marker,row0=0x4e,row1=0x51;
#endif
	static constexpr std::uint16_t rollbackBits=48;
	static constexpr unsigned extension=8;
	static constexpr std::uint32_t envelope=280, picoTable=180, fg16Table=216, ignored=20;
	static std::uint32_t word(const Byte* p){
		return p[0] | (std::uint32_t(p[1])<<8) | (std::uint32_t(p[2])<<16) | (std::uint32_t(p[3])<<24);
	}
	static std::array<Byte,4> le(std::uint32_t x){
		return {{Byte(x),Byte(x>>8),Byte(x>>16),Byte(x>>24)}};
	}
	static bool sha(const Byte* a,std::size_t n,const Byte* b,std::size_t m,FirmwareDigest& digest){
		mbedtls_sha256_context hash;
		mbedtls_sha256_init(&hash);
		const bool ok=!mbedtls_sha256_starts(&hash,0) && !mbedtls_sha256_update(&hash,a,n) &&
			!mbedtls_sha256_update(&hash,b,m) && !mbedtls_sha256_finish(&hash,digest.data());
		mbedtls_sha256_free(&hash);
		return ok;
	}
	static bool isFg16(Pico2Role role){
		return role==Pico2Role::Sss44Left || role==Pico2Role::Sss44RamLeft;
	}
	enum class Use { Update, Installed };
	static std::uint8_t slot(const Pico2Target& t,const Pico2Release& release,Use use){
		if(!firmwareTarget(t.board,t.role) || release.board!=t.board || t.role!=release.role ||
			!t.installedVersion || !t.enabled ||
			((t.enabled|t.revoked)&0xf0) || release.unsignedImage==FirmwareDigest{} ||
			release.signingKey==FirmwareDigest{}){ return 0; }
		if(t.floor.bits || t.floor.minimum){
			if(!t.floor.valid() || t.floor.bits!=rollbackBits || !release.rollback || release.rollback>=rollbackBits){
				return 0;
			}
		}else if(release.rollback || use==Use::Installed){ return 0; }
		if(use==Use::Installed){
			if(release.version!=t.installedVersion || release.rollback!=t.floor.minimum){ return 0; }
		}else if(release.version<=t.installedVersion || (release.rollback && release.rollback<=t.floor.minimum)){
			return 0;
		}
		std::uint8_t mask=0;
		for(unsigned i=0;i<t.keys.size();++i){
			if((t.enabled&(1u<<i)) && t.keys[i]==FirmwareDigest{}){ return 0; }
			if(release.signingKey==t.keys[i]){
				if(mask){ return 0; }
				mask=static_cast<std::uint8_t>(1u<<i);
			}
		}
		return (mask&t.enabled) && !(mask&t.revoked)?mask:0;
	}
	static bool signature(mbedtls_ecp_group_id groupId,const Byte* key,const Byte* rs,const FirmwareDigest& hash){
		// 曲線と鍵の選択は呼出し側で固定し、外部入力から切り替えない。
		std::array<Byte,65> point{{4}};
		std::copy_n(key,64,point.begin()+1);
		mbedtls_ecp_group group; mbedtls_ecp_group_init(&group);
		mbedtls_ecp_point q; mbedtls_ecp_point_init(&q);
		mbedtls_mpi r,s; mbedtls_mpi_init(&r); mbedtls_mpi_init(&s);
		const bool ok=!mbedtls_ecp_group_load(&group,groupId) &&
			!mbedtls_ecp_point_read_binary(&group,&q,point.data(),point.size()) &&
			!mbedtls_ecp_check_pubkey(&group,&q) && !mbedtls_mpi_read_binary(&r,rs,32) &&
			!mbedtls_mpi_read_binary(&s,rs+32,32) &&
			!mbedtls_ecdsa_verify(&group,hash.data(),hash.size(),&q,&r,&s);
		mbedtls_mpi_free(&s); mbedtls_mpi_free(&r);
		mbedtls_ecp_point_free(&q); mbedtls_ecp_group_free(&group);
		return ok;
	}
	// 固定SDK 2.1.1のBinary Info。XIPポインタは範囲確認後に限り画像内のオフセットへ変換する。
	template<std::size_t N> static bool text(const Byte* image,std::uint32_t address,std::uint32_t endAddr,const char (&value)[N]){
		if(address<base+4096 || address>endAddr || endAddr-address<N){ return false; }
		return std::equal(value,value+N,image+(address-base));
	}
	static bool purpose(const Byte* image,std::uint32_t copy,std::uint32_t bytes,Pico2Role role){
		const bool fg16=isFg16(role);
		const auto count=fg16?8u:12u;
		const auto entries=base+copy-count*4;
		// 先頭の固定ヘッダとRAM初期値のコピー表。未知のサイズ、別レイアウトを受理しない。
		if(word(image+0x124)!=0x7188ebf2 || word(image+0x128)!=entries || word(image+0x12c)!=base+copy ||
			word(image+0x130)!=base+0x1b0 || word(image+0x134)!=0xe71aa390 ||
			word(image+0x1b0)!=base+copy || word(image+0x1b4)!=ram+0x110 || word(image+0x1b8)!=ram+0x110+bytes){
			return false;
		}
		bool board=false,name=false;
		for(unsigned i=0;i<count;++i){
			const auto address=word(image+(entries-base)+i*4);
			if(address<base+4096 || address>entries-8 || address%4){ return false; }
			const auto* entry=image+(address-base);
			const auto id=word(entry+4);
			if(id!=0x02031c86 && id!=0xb63cffbb){ continue; }
			if(word(entry)!=0x50520006 || address>entries-12){ return false; }
			const auto value=word(entry+8);
			if(id==0xb63cffbb){
				if(board || !(fg16?text(image,value,entries,"rp2350ss_fg16"):text(image,value,entries,"pico2"))){ return false; }
				board=true;
			}else{
				if(name){ return false; }
				switch(role){
				case Pico2Role::Minimal: name=text(image,value,entries,"keycore_pico2_minimal"); break;
				case Pico2Role::Integrated: name=text(image,value,entries,"keycore_pico2_integrated"); break;
				case Pico2Role::Sss44Left: name=text(image,value,entries,"sss44_auth_left"); break;
				case Pico2Role::Sss44RamLeft: name=text(image,value,entries,"sss44_ram_left"); break;
				default: return false;
				}
				if(!name){ return false; }
			}
		}
		return name && board;
	}
	static bool layout(const Byte* image,std::uint32_t n,const Pico2Release& release,std::uint32_t partition){
		// nは署名ブロック先頭。ロードマップはSRAM消去と4つの連続したロード範囲のみ。
		const Byte* f=image+first;
		const Byte* block=image+n;
		const auto extra=release.rollback?extension:0u;
		const auto start=release.rollback?imageMarker:marker;
		const auto* shifted=block+extra;
		const Byte* last=block-partition-ignored;
		const std::uint32_t entry=word(image+4);
		if(word(image)!=top || entry!=base+0x165 || word(f)!=start || word(f+4)!=0x10210142 ||
			word(f+8)!=0x248 || word(f+12)!=0x80000 || word(f+16)!=0x3ff ||
			word(f+20)!=n-partition-ignored-first || word(f+24)!=end ||
			word(last)!=marker || word(last+4)!=0x1fe || word(last+8)!=0x1ff ||
			word(last+12)!=ignored || word(last+16)!=end || word(block-partition)!=marker ||
			word(block-8)!=partition || word(block-4)!=end){ return false; }
		// 固定の機種別区画表全体（最後のリンクと終端を除く）。権限変更・追加区画も拒否する。
		const FirmwareDigest pico{{0x57,0x20,0xc2,0xb8,0x67,0x0c,0x14,0x8b,0x8a,0x11,0xb9,0x02,0x24,0xda,0xd5,0x5a,
			0xab,0x48,0x53,0x46,0x12,0x5b,0x2f,0x58,0xbb,0x16,0x70,0x32,0x94,0xaf,0x26,0xb5}};
		const FirmwareDigest fg16{{0xa5,0x1c,0x96,0x16,0x65,0x42,0xcc,0x38,0xbe,0x09,0x1c,0x1f,0xc7,0x98,0xf2,0xd0,
			0xc3,0xd6,0x94,0x6f,0xfa,0x2d,0x8a,0xbe,0x11,0x42,0x4d,0xaa,0x7b,0xc3,0x94,0x0c}};
		const auto& table=partition==fg16Table?fg16:pico;
		FirmwareDigest actual{};
		if(mbedtls_sha256(block-partition,partition-8,actual.data(),0) || actual!=table){ return false; }
		if(word(block)!=start || word(block+4)!=0x10210142 || word(block+12)!=release.version){ return false; }
		if(release.rollback){
			// VERSIONは4語。2組の先頭行、順序、末尾の予約16ビットまで固定する。
			if(word(block+8)!=0x02000448 || word(block+16)!=((row0<<16)|release.rollback) ||
				word(block+20)!=row1){ return false; }
		}else if(word(block+8)!=0x248){ return false; }
		const auto copy=word(shifted+52), bytes=word(shifted+64);
		if(copy<4096 || copy>n-partition-ignored || !bytes || (copy|bytes)&3u ||
			bytes!=n-partition-ignored-copy || bytes>0x2007c000-0x20000110 || !purpose(image,copy,bytes,release.role)){ return false; }
		const auto map=28u+extra;
		const std::uint32_t expected[]={0x344,entry,top,0x05001006,
			0,ram,top-ram,0u-n-map,base,copy,copy-n-map,ram+0x110,bytes,
			0u-partition-ignored-map,base+n-partition-ignored,ignored,0u-partition-map,base+n-partition,partition,
			0x01000247,25+extra/4,0x01002109};
		for(std::size_t i=0;i<sizeof(expected)/sizeof(*expected);++i){
			if(word(shifted+16+4*i)!=expected[i]){ return false; }
		}
		return word(shifted+232)==0x94b && word(shifted+268)==0x42ff+((extra/4)<<8) &&
			word(shifted+272)==first-n && word(shifted+276)==end;
	}
	static bool validate(const Byte* image,std::size_t size,const Pico2Target& target,
			const Pico2Release& release,Use use,Pico2Verified& out){
		out={};
		const auto mask=slot(target,release,use);
		const auto partition=isFg16(target.role)?fg16Table:picoTable;
		const auto extra=release.rollback?extension:0u;
		if(!mask || !image || size<4096+partition+ignored+envelope+extra || size>1024*1024 || (size&3u)){ return false; }
		const auto n=static_cast<std::uint32_t>(size-envelope-extra);
		if(!layout(image,n,release,partition)){ return false; }
		const Byte* block=image+n;
		const Byte* proof=block+extra;
		// sealが差し替えた区画末尾のリンクだけを元に戻し、承認済み無署名BIN全体と照合する。
		const auto link=le(first-(n-partition));
		Byte tail[8]; std::copy(link.begin(),link.end(),tail); std::copy_n(block-4,4,tail+4);
		FirmwareDigest digest{};
		if(!sha(image,n-8,tail,8,digest) || digest!=release.unsignedImage ||
			mbedtls_sha256(proof+104,64,digest.data(),0) || digest!=release.signingKey){ return false; }
		// 消去エントリは4バイトの長さ、続いて全ロード内容とHASH_DEFまでを署名する。
		const auto clear=le(top-ram);
		if(!sha(clear.data(),clear.size(),image,n+100+extra,digest) ||
			!std::equal(digest.begin(),digest.end(),proof+236) ||
			!signature(MBEDTLS_ECP_DP_SECP256K1,proof+104,proof+168,digest) ||
			mbedtls_sha256(image,size,digest.data(),0)){ return false; }
		out={digest,release.version,mask,release.rollback,target.floor.bits};
		return true;
	}
public:
	static bool verify(const Byte* image,std::size_t size,const Pico2Target& target,
			const Pico2Release& release,Pico2Verified& out){
		return validate(image,size,target,release,Use::Update,out);
	}
};
} }

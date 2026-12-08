#pragma once
#include "key_binding.hpp"
namespace keycore {
// 許可範囲はボードの信頼済みポリシーから供給し、画像の値で緩和しない。
struct OathBindingPolicy {
	std::uint32_t board=0;
	unsigned layers=0,keys=0;
	std::uint64_t allowed=0;
	bool valid() const{ return board && layers && layers<=32 && keys && keys<=64 && (keys==64 || !(allowed>>keys)); }
	bool permits(unsigned layer,unsigned key) const{ return valid() && layer<layers && key<keys && (allowed&(std::uint64_t{1}<<key)); }
};
// KCOB v1は認証済み個体専用の割当画像。真正性・永続世代・保存確定は外側の保護Storeが保証する。
// 共有キーマップへは収録しない。RAMの解除/割当世代は永続画像から復元しない。
template<std::size_t Capacity> class OathBindingImage {
	static_assert(Capacity>0 && Capacity<=2048,"invalid OATH binding capacity");
	using Bindings=OathKeyBindings<Capacity>;
	static void put(std::uint8_t* p,std::uint64_t value,unsigned count){ for(unsigned i=0;i<count;++i){ p[i]=static_cast<std::uint8_t>(value>>(8*i)); } }
	static std::uint64_t get(const std::uint8_t* p,unsigned count){ std::uint64_t value=0; for(unsigned i=0;i<count;++i){ value|=std::uint64_t(p[i])<<(8*i); } return value; }
public:
	static constexpr std::size_t Header=16,EntryBytes=10,Bytes=Header+EntryBytes*Capacity;
	using Image=std::array<std::uint8_t,Bytes>;
	// 削除済みIDやボードポリシーに反する割当は出力しない。正規のレイヤー・物理ID順とする。
	template<class Exists> static bool encode(const Bindings& source,const OathBindingPolicy& policy,Exists exists,Image& out){
		if(!policy.valid()){ return false; }
		Image image{}; image[0]='K'; image[1]='C'; image[2]='O'; image[3]='B'; image[4]=1; image[5]=static_cast<std::uint8_t>(policy.layers); image[6]=static_cast<std::uint8_t>(policy.keys); put(image.data()+8,policy.board,4); put(image.data()+14,Capacity,2);
		std::size_t count=0;
		for(const auto& e:source.entries_){ if(e.id){ if(!policy.permits(e.layer,e.key) || !exists(e.id)){ return false; } ++count; } }
		std::size_t offset=Header;
		for(unsigned layer=0;layer<policy.layers;++layer){ for(unsigned key=0;key<policy.keys;++key){ const auto id=source.lookup(layer,key); if(id){ image[offset]=static_cast<std::uint8_t>(layer); image[offset+1]=static_cast<std::uint8_t>(key); put(image.data()+offset+2,id,8); offset+=EntryBytes; } } }
		if(offset!=Header+EntryBytes*count){ return false; }
		put(image.data()+12,count,2); out=image; return true;
	}
	// 認証・保存済み画像を単一実行文脈で一括反映する。失敗時は既存割当を一切変更しない。
	template<class Exists,class Permit> static bool decode(const std::uint8_t* p,std::size_t n,const OathBindingPolicy& policy,std::uint64_t expected,Exists exists,Permit permit,Bindings& out){
		if(!policy.valid() || !p || n!=Bytes || p[0]!='K' || p[1]!='C' || p[2]!='O' || p[3]!='B' || p[4]!=1 || p[5]!=policy.layers || p[6]!=policy.keys || p[7] || get(p+8,4)!=policy.board || get(p+14,2)!=Capacity || !expected || expected!=out.generation_ || expected==UINT64_MAX || !permit()){ return false; }
		const auto count=get(p+12,2); if(count>Capacity){ return false; }
		Bindings candidate; unsigned previous=0;
		for(std::size_t i=0;i<Capacity;++i){
			const auto* e=p+Header+i*EntryBytes;
			if(i>=count){ for(std::size_t j=0;j<EntryBytes;++j){ if(e[j]){ return false; } } continue; }
			const unsigned layer=e[0],key=e[1],position=layer*64+key; const auto id=get(e+2,8);
			if(!policy.permits(layer,key) || (i && position<=previous) || !id || !exists(id) || !candidate.set(layer,key,id)){ return false; }
			previous=position;
		}
		if(!permit() || expected!=out.generation_){ return false; }
		out.entries_=candidate.entries_; ++out.generation_; return true;
	}
};
}

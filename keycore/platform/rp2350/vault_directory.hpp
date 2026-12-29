#pragma once
#include "../../auth/secret/manager_vault_data.hpp"
#include "../../auth/secret/manager_vault_snapshot.hpp"
#include <mbedtls/sha256.h>

namespace keycore { namespace rp2350 { namespace vault_directory {
// 0096。1区画に4件、1件を認証付きの4ページに収める。位置は固定して外部からポインタを受けない。
using Byte=std::uint8_t;
using Word=std::uint32_t;
using Id=std::array<Byte,16>;
using Hash=std::array<Byte,32>;
constexpr unsigned Page=256, Sector=4096, Group=4, Frame=Sector/Group;
constexpr unsigned PerIndex=12, Groups=Group*PerIndex, Capacity=Groups*Group;
constexpr unsigned Payload=Frame-vault_data_detail::HeaderSize-vault_data_detail::NonceSize-vault_data_detail::TagSize;
constexpr unsigned Entry=40, IndexBytes=PerIndex*2*Entry;
static_assert(IndexBytes<=Payload && Payload==963,"vault index geometry");
using Item=SecretBuffer<Payload>;
using Image=VaultDataImage<Payload>;
using Format=VaultSnapshot<Payload,4>;
using Manifest=std::array<Byte,60>;
using vault_data_detail::put32;
inline Word get32(const Byte* p){
	Word value=0;
	for(unsigned i=0;i<4;++i){ value|=static_cast<Word>(p[i])<<(8*i); }
	return value;
}
inline bool zero(const Byte* p,std::size_t n){ return !vault_data_detail::nonzero(p,n); }
inline Format format(){
	// サービス、アカウント、パスワード、メモ。上限は文字数でなくバイト数。
	return Format(std::array<VaultSnapshotSpec,4>{{{1,180},{2,128},{3,256},{4,358}}});
}
inline bool empty(Item& out){ return format().encodeDisjoint(out,{{{1},{2},{3},{4}}}); }
inline bool complete(const Format::Records& r){ return r[0].size && r[2].size; }
inline bool validItem(const Item& item){
	Format::Records r;
	return format().decode(r,item) && (complete(r) || (!r[0].size && !r[1].size && !r[2].size && !r[3].size));
}
struct Ref {
	Word generation=0;
	unsigned bank=0,changed=0;
	Hash digest{};
	bool valid(Word max) const{
		return generation>=2 && generation<=max && bank<3 && changed<Group && digest!=Hash{};
	}
	void encode(Byte* out) const{
		put32(out,generation); out[4]=static_cast<Byte>(bank); out[5]=static_cast<Byte>(changed);
		out[6]=out[7]=0;
		std::copy(digest.begin(),digest.end(),out+8);
	}
	static Ref read(const Byte* in){
		Ref r;
		r.generation=get32(in); r.bank=in[4]; r.changed=in[5];
		std::copy_n(in+8,r.digest.size(),r.digest.begin());
		return r;
	}
};
// 各区画の現用と、直近に明示保存された変更前の区画。復元できるのは変更対象の1件だけ。
struct Pair {
	Ref live{},history{};
	bool decode(const Byte* in,Word max){
		live=Ref::read(in); history=Ref::read(in+Entry);
		if(!live.generation){ return zero(in,2*Entry); }
		if(!live.valid(max) || in[6] || in[7]){ return false; }
		return !history.generation?zero(in+Entry,Entry):
			history.valid(live.generation-1) && history.bank!=live.bank && !in[Entry+6] && !in[Entry+7];
	}
	unsigned freeBank() const{
		unsigned b=0;
		while((live.generation && live.bank==b) || (history.generation && history.bank==b)){ ++b; }
		return b;
	}
	void encode(Byte* out) const{ live.encode(out); history.encode(out+Entry); }
};
inline Manifest manifest(const Id& vault,Word generation,const Hash& hash){
	Manifest out{{'K','C','V','5',1,Groups,Group,3}};
	std::copy(vault.begin(),vault.end(),out.begin()+8);
	put32(out.data()+24,generation);
	std::copy(hash.begin(),hash.end(),out.begin()+28);
	return out;
}
// コミット前の同一世代で作成された別候補も拒否するため、暗号文・nonce・タグを含む区画全体を照合する。
struct Block {
	std::array<Byte,Sector> bytes{};
	bool hash(Hash& digest) const{ return !mbedtls_sha256(bytes.data(),bytes.size(),digest.data(),0) && digest!=Hash{}; }
	bool matches(const Hash& expected) const{ Hash h; return hash(h) && h==expected; }
	const Byte* frame(unsigned i) const{ return bytes.data()+Frame*i; }
	void set(unsigned i,const Image& image){ std::copy(image.bytes.begin(),image.bytes.end(),bytes.begin()+Frame*i); }
};
}}}

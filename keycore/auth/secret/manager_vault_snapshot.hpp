#pragma once
#include "secret_buffer.hpp"
#include <algorithm>
#include <array>
#include <functional>
namespace keycore {
struct VaultSnapshotSpec { std::uint32_t id; std::size_t capacity; };
struct VaultSnapshotRecord { std::uint32_t id=0; const std::uint8_t* data=nullptr; std::size_t size=0; };
// 許可リストに従う固定長スナップショット。長さ0は空レコードを表す。
template<std::size_t N,std::size_t Count> class VaultSnapshot {
	static_assert(N<=4096 && N>=9 && Count>0 && Count<=(N-9)/8,"invalid snapshot geometry");
	std::array<VaultSnapshotSpec,Count> specs_;
	static void put(std::uint8_t* p,std::uint32_t v){ for(unsigned i=0;i<4;++i){ p[i]=static_cast<std::uint8_t>(v>>(8*i)); } }
	static std::uint32_t get(const std::uint8_t* p){ std::uint32_t v=0; for(unsigned i=0;i<4;++i){ v|=static_cast<std::uint32_t>(p[i])<<(8*i); } return v; }
	static bool zeros(const std::uint8_t* p,std::size_t n){ return std::all_of(p,p+n,[](std::uint8_t b){ return b==0; }); }
public:
	using Records=std::array<VaultSnapshotRecord,Count>;
	explicit VaultSnapshot(const std::array<VaultSnapshotSpec,Count>& specs):specs_(specs){}
	bool valid() const{
		std::size_t remaining=N-9-8*Count; std::uint32_t previous=0;
		for(const auto& s:specs_){ if(s.id<=previous || !s.capacity || s.capacity>remaining){ return false; } previous=s.id; remaining-=s.capacity; }
		return true;
	}
	// 出力と重ならない入力専用。全検査後に直接構築し、失敗時は出力を維持する。
	bool encodeDisjoint(SecretBuffer<N>& out,const Records& records) const{
		if(!valid()){ return false; }
		const std::less<const std::uint8_t*> less{};
		const auto* begin=out.data(); const auto* end=begin+N;
		for(std::size_t i=0;i<Count;++i){
			const auto& s=specs_[i]; const auto& r=records[i];
			if(r.id!=s.id || r.size>s.capacity || (r.size && !r.data)){ return false; }
			if(r.size && less(r.data,end) && less(begin,r.data+r.size)){ return false; }
		}
		out.clear(); auto* p=out.data();
		p[0]='K'; p[1]='C'; p[2]='V'; p[3]='S'; p[4]=1; put(p+5,Count); std::size_t offset=9;
		for(std::size_t i=0;i<Count;++i){
			const auto& s=specs_[i]; const auto& r=records[i];
			put(p+offset,r.id); put(p+offset+4,static_cast<std::uint32_t>(r.size));
			if(r.size){ std::copy_n(r.data,r.size,p+offset+8); }
			offset+=8+s.capacity;
		}
		return true;
	}
	// 入力が出力内の参照でも使用できる従来経路。候補を完成させてから出力を更新する。
	bool encode(SecretBuffer<N>& out,const Records& records) const{
		SecretBuffer<N> candidate;
		if(!encodeDisjoint(candidate,records)){ return false; }
		std::copy_n(candidate.data(),N,out.data()); return true;
	}
	// 全レコードと未使用領域を検証した後だけ参照を返す。参照は入力バッファの寿命内でのみ使用する。
	bool decode(Records& out,const SecretBuffer<N>& image) const{
		out={};
		if(!valid()){ return false; }
		const auto* p=image.data();
		if(p[0]!='K' || p[1]!='C' || p[2]!='V' || p[3]!='S' || p[4]!=1 || get(p+5)!=Count){ return false; }
		Records candidate{}; std::size_t offset=9;
		for(std::size_t i=0;i<Count;++i){
			const auto& s=specs_[i]; const auto size=get(p+offset+4);
			if(get(p+offset)!=s.id || size>s.capacity || !zeros(p+offset+8+size,s.capacity-size)){ return false; }
			candidate[i]={s.id,p+offset+8,size}; offset+=8+s.capacity;
		}
		if(!zeros(p+offset,N-offset)){ return false; }
		out=candidate; return true;
	}
};
}

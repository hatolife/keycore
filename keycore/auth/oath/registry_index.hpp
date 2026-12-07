#pragma once
#include <array>
#include <cstddef>
#include <cstdint>
namespace keycore {
// KCOI v1は物理スロットと再利用しない論理IDの対応を認証済み保存庫内に保持する。
template<std::size_t Slots> class OathRegistryIndex {
	static_assert(Slots>0 && Slots<=5,"invalid OATH slot count");
	std::uint64_t last_=0;
	std::array<std::uint64_t,Slots> ids_{};
	static void put(std::uint8_t* p,std::uint64_t v){ for(unsigned i=0;i<8;++i){ p[i]=static_cast<std::uint8_t>(v>>(8*i)); } }
	static std::uint64_t get(const std::uint8_t* p){ std::uint64_t v=0; for(unsigned i=0;i<8;++i){ v|=std::uint64_t(p[i])<<(8*i); } return v; }
public:
	static constexpr std::size_t Bytes=16+8*Slots;
	using Image=std::array<std::uint8_t,Bytes>;
	std::uint64_t idAt(std::size_t slot) const{ if(slot>=Slots){ return 0; } return ids_[slot]; }
	std::size_t find(std::uint64_t id) const{ if(id){ for(std::size_t i=0;i<Slots;++i){ if(ids_[i]==id){ return i; } } } return Slots; }
	// 空きスロットのみを再利用し、発行済みIDを復活させない。
	bool insert(std::size_t slot,std::uint64_t& id){
		if(slot>=Slots || ids_[slot] || last_==UINT64_MAX){ return false; }
		ids_[slot]=++last_; id=last_; return true;
	}
	bool erase(std::uint64_t id){ const auto slot=find(id); if(slot==Slots){ return false; } ids_[slot]=0; return true; }
	Image encode() const{
		Image p{}; p[0]='K'; p[1]='C'; p[2]='O'; p[3]='I'; p[4]=1; p[5]=static_cast<std::uint8_t>(Slots); put(p.data()+8,last_);
		for(std::size_t i=0;i<Slots;++i){ put(p.data()+16+8*i,ids_[i]); } return p;
	}
	// 不正な画像は既存状態を変更せず拒否する。真正性と巻戻し拒否は外側の保存庫が担当する。
	bool decode(const std::uint8_t* p,std::size_t n){
		if(!p || n!=Bytes || p[0]!='K' || p[1]!='C' || p[2]!='O' || p[3]!='I' || p[4]!=1 || p[5]!=Slots || p[6] || p[7]){ return false; }
		OathRegistryIndex candidate; candidate.last_=get(p+8);
		for(std::size_t i=0;i<Slots;++i){ const auto id=get(p+16+8*i); if(id>candidate.last_ || (id && candidate.find(id)!=Slots)){ return false; } candidate.ids_[i]=id; }
		*this=candidate; return true;
	}
};
}

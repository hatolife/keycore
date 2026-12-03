#pragma once
#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
namespace keycore {
enum class OwnerLogState { Empty, Ready, Fault };
enum class OwnerLogWrite { Saved, Conflict, Denied, Full, Failed, Uncertain };
// 消去を行わない認証済み追記ログ。Backendは専用領域を排他所有し、read/programはページ単位とする。
// Authは個体・用途専用の信頼済み鍵による32byte MACを生成する。物理的な末尾消去や領域全体の巻戻しは別途対策が必要。
template<std::size_t N,std::size_t Page,std::size_t Slots,class Backend,class Auth> class ManagerOwnerLog {
	static_assert(N>0 && Page>=16 && Slots>0 && Slots<=0xffffffffu,"invalid log geometry");
	static constexpr std::size_t Bytes=((8+N+32+Page-1)/Page)*Page;
	static constexpr std::size_t TagOffset=Bytes-32;
	using Frame=std::array<std::uint8_t,Bytes>;
public:
	using Payload=std::array<std::uint8_t,N>;
private:
	Backend& backend_;
	Auth& auth_;
	bool fault_=false;
	static bool blank(const Frame& f){ return std::all_of(f.begin(),f.end(),[](std::uint8_t b){ return b==0xff; }); }
	static void put32(std::uint8_t* out,std::uint32_t v){ for(unsigned i=0;i<4;++i){ out[i]=static_cast<std::uint8_t>(v>>(8*i)); } }
	bool read(std::size_t slot,Frame& f){ for(std::size_t p=0;p<Bytes;p+=Page){ if(!backend_.read(slot*Bytes+p,f.data()+p,Page)){ return false; } } return true; }
	bool valid(const Frame& f,std::size_t slot){
		Frame expected{}; expected[0]='K'; expected[1]='C'; expected[2]='O'; expected[3]=1; put32(expected.data()+4,static_cast<std::uint32_t>(slot+1));
		if(!std::equal(expected.begin(),expected.begin()+8,f.begin()) || !std::all_of(f.begin()+8+N,f.begin()+TagOffset,[](std::uint8_t b){ return b==0; })){ return false; }
		std::array<std::uint8_t,32> tag{};
		if(!auth_.mac(f.data(),TagOffset,tag.data())){ return false; }
		std::uint8_t diff=0; for(std::size_t i=0;i<tag.size();++i){ diff|=tag[i]^f[TagOffset+i]; } return diff==0;
	}
	OwnerLogState scan(Payload& out,std::size_t& used){
		if(fault_){ return OwnerLogState::Fault; }
		Frame f; Payload latest{}; used=0; bool gap=false;
		for(std::size_t i=0;i<Slots;++i){
			if(!read(i,f)){ fault_=true; return OwnerLogState::Fault; }
			if(blank(f)){ gap=true; continue; }
			if(gap || !valid(f,i)){ fault_=true; return OwnerLogState::Fault; }
			std::copy_n(f.begin()+8,N,latest.begin()); ++used;
		}
		if(!used){ return OwnerLogState::Empty; }
		out=latest; return OwnerLogState::Ready;
	}
public:
	ManagerOwnerLog(Backend& backend,Auth& auth):backend_(backend),auth_(auth){}
	ManagerOwnerLog(const ManagerOwnerLog&)=delete;
	ManagerOwnerLog& operator=(const ManagerOwnerLog&)=delete;
	static constexpr std::size_t recordBytes(){ return Bytes; }
	static constexpr std::size_t regionBytes(){ return Bytes*Slots; }
	// Emptyは未登録の証明ではない。上位層の信頼済み製造状態と照合する。
	OwnerLogState load(Payload& out){ std::size_t used=0; return scan(out,used); }
	// expectedがnullptrの場合は空領域のみ許可する。初回登録の許可は呼出し側が別途確認する。
	template<class Guard> OwnerLogWrite append(const Payload* expected,const Payload& next,Guard guard){
		Payload current{}; std::size_t used=0; const auto state=scan(current,used);
		if(state==OwnerLogState::Fault){ return OwnerLogWrite::Failed; }
		if((expected && (state!=OwnerLogState::Ready || current!=*expected)) || (!expected && state!=OwnerLogState::Empty)){ return OwnerLogWrite::Conflict; }
		if(used==Slots){ return OwnerLogWrite::Full; }
		Frame f{}; f[0]='K'; f[1]='C'; f[2]='O'; f[3]=1; put32(f.data()+4,static_cast<std::uint32_t>(used+1));
		std::copy(next.begin(),next.end(),f.begin()+8);
		if(!auth_.mac(f.data(),TagOffset,f.data()+TagOffset)){ return OwnerLogWrite::Failed; }
		for(std::size_t p=0;p<Bytes;p+=Page){
			if(!guard()){ if(!p){ return OwnerLogWrite::Denied; } fault_=true; return OwnerLogWrite::Uncertain; }
			if(!backend_.program(used*Bytes+p,f.data()+p,Page)){ fault_=true; return OwnerLogWrite::Uncertain; }
		}
		Frame verified;
		if(!read(used,verified) || verified!=f || !valid(verified,used)){ fault_=true; return OwnerLogWrite::Uncertain; }
		return OwnerLogWrite::Saved;
	}
};
}

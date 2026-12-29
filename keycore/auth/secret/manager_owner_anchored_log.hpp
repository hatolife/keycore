#pragma once
#include "manager_owner_log.hpp"
namespace keycore {
// 信頼済み最新記録。連番0は製造時の未登録状態だけを表す。
struct OwnerAnchor {
	std::uint32_t revision=0;
	std::array<std::uint8_t,32> tag{};
};
inline bool operator==(const OwnerAnchor& a,const OwnerAnchor& b){ return a.revision==b.revision && a.tag==b.tag; }
enum class OwnerAnchorWrite { Saved, Conflict, Denied, Failed, Uncertain };
// Anchorは領域と独立した耐電源断・巻戻し拒否の比較交換を提供する。通常Flashの二重スロットだけでは満たせない。
// Backendは独立消去可能なSlots領域を排他所有する。Authは個体・用途専用MAC、全コールバックは非再入とする。
template<std::size_t N,std::size_t Page,class Backend,class Auth,class Anchor,unsigned Slots=2> class ManagerOwnerAnchoredLog {
	static_assert(N>0 && Page>=16 && Slots>=2 && Slots<=256,"invalid geometry");
	static constexpr std::size_t Bytes=((8+N+32+Page-1)/Page)*Page, TagOffset=Bytes-32;
	using Frame=std::array<std::uint8_t,Bytes>;
public:
	using Payload=std::array<std::uint8_t,N>;
private:
	Backend& backend_;
	Auth& auth_;
	Anchor& anchor_;
	bool fault_=false;
	// 残量を返せるアンカーだけを事前判定する。既存の実装は確定時の判定を維持する。
	template<class A> static auto capacity(const A& a,int)->decltype(a.hasCommitCapacity()){ return a.hasCommitCapacity(); }
	template<class A> static bool capacity(const A&,...){ return true; }
	// 領域数は信頼済みの固定構成。2領域は従来の形式1を維持し、異なる配置の誤読をMAC内で拒否する。
	static unsigned slot(std::uint32_t r){ return static_cast<unsigned>((r-1)%Slots); }
	static void header(std::uint8_t* f,std::uint32_t r){ f[0]='K'; f[1]='C'; f[2]='A'; f[3]=static_cast<std::uint8_t>(Slots-1); for(unsigned i=0;i<4;++i){ f[4+i]=static_cast<std::uint8_t>(r>>(8*i)); } }
	bool read(unsigned s,Frame& f){ for(std::size_t p=0;p<Bytes;p+=Page){ if(!backend_.read(s,p,f.data()+p,Page)){ return false; } } return true; }
	bool valid(const Frame& f,const OwnerAnchor& a){
		std::array<std::uint8_t,8> expected{}; header(expected.data(),a.revision);
		if(!std::equal(expected.begin(),expected.end(),f.begin()) || !std::all_of(f.begin()+8+N,f.begin()+TagOffset,[](std::uint8_t b){ return b==0; })){ return false; }
		std::array<std::uint8_t,32> tag{};
		if(!auth_.mac(f.data(),TagOffset,tag.data())){ return false; }
		std::uint8_t diff=0; for(std::size_t i=0;i<tag.size();++i){ diff|=tag[i]^a.tag[i]; diff|=tag[i]^f[TagOffset+i]; } return diff==0;
	}
	OwnerLogState fail(){ fault_=true; return OwnerLogState::Fault; }
	template<class Visit> OwnerLogState scan(OwnerAnchor& a,Visit visit){
		if(fault_ || !anchor_.load(a)){ return fail(); }
		if(!a.revision){ if(a.tag!=OwnerAnchor{}.tag){ return fail(); } return OwnerLogState::Empty; }
		Frame f; if(!read(slot(a.revision),f) || !valid(f,a)){ return fail(); }
		visit(f.begin()+8); return OwnerLogState::Ready;
	}
	OwnerLogState inspect(const Payload* expected,bool& matches,OwnerAnchor& a){
		bool equal=false;
		const auto state=scan(a,[&](const std::uint8_t* payload){ equal=expected && std::equal(expected->begin(),expected->end(),payload); });
		if(state!=OwnerLogState::Fault){ matches=equal || (state==OwnerLogState::Empty && !expected); }
		return state;
	}
public:
	ManagerOwnerAnchoredLog(Backend& b,Auth& auth,Anchor& anchor):backend_(b),auth_(auth),anchor_(anchor){}
	ManagerOwnerAnchoredLog(const ManagerOwnerAnchoredLog&)=delete;
	ManagerOwnerAnchoredLog& operator=(const ManagerOwnerAnchoredLog&)=delete;
	// load後に限り、関連するデータや索引の消去前にも同じ情報を参照できる。
	bool hasCommitCapacity() const{ return !fault_ && capacity(anchor_,0); }
	static constexpr std::size_t recordBytes(){ return Bytes; }
	OwnerLogState load(Payload& out){ OwnerAnchor a; return scan(a,[&](const std::uint8_t* payload){ std::copy_n(payload,N,out.begin()); }); }
	// 認証済み現用画像と期待値を比較する。Fault時は比較結果を変更しない。
	OwnerLogState matches(const Payload* expected,bool& equal){ OwnerAnchor a; return inspect(expected,equal,a); }
	// 非現用領域だけを消去し、認証済み読み戻し後に最新記録を切り替える。切替前の中断では現用領域を維持する。
	template<class Guard> OwnerLogWrite append(const Payload* expected,const Payload& next,Guard guard){
		OwnerAnchor before; bool equal=false; const auto state=inspect(expected,equal,before);
		if(state==OwnerLogState::Fault){ return OwnerLogWrite::Failed; }
		if(!equal){ return OwnerLogWrite::Conflict; }
		if(before.revision==0xffffffffu || !hasCommitCapacity()){ return OwnerLogWrite::Full; }
		OwnerAnchor after; after.revision=before.revision+1;
		Frame f{}; header(f.data(),after.revision); std::copy(next.begin(),next.end(),f.begin()+8);
		if(!auth_.mac(f.data(),TagOffset,after.tag.data())){ return OwnerLogWrite::Failed; }
		std::copy(after.tag.begin(),after.tag.end(),f.begin()+TagOffset);
		const auto dest=slot(after.revision);
		if(!guard()){ return OwnerLogWrite::Denied; }
		if(!backend_.erase(dest)){ return OwnerLogWrite::Failed; }
		for(std::size_t p=0;p<Bytes;p+=Page){
			if(!guard()){ return OwnerLogWrite::Denied; }
			if(!backend_.program(dest,p,f.data()+p,Page)){ return OwnerLogWrite::Failed; }
		}
		// 全ページを元画像と照合し、同一と確認した画像のMACを再検証する。
		std::array<std::uint8_t,Page> verified;
		for(std::size_t p=0;p<Bytes;p+=Page){
			if(!backend_.read(dest,p,verified.data(),Page) || !std::equal(verified.begin(),verified.end(),f.begin()+p)){ return OwnerLogWrite::Failed; }
		}
		if(!valid(f,after)){ return OwnerLogWrite::Failed; }
		if(!guard()){ return OwnerLogWrite::Denied; }
		// Anchor側でも不可逆な比較交換の直前にguardを検査する。結果不明は同一インスタンスを停止する。
		switch(anchor_.replace(before,after,guard)){
		case OwnerAnchorWrite::Saved: return OwnerLogWrite::Saved;
		case OwnerAnchorWrite::Conflict: fault_=true; return OwnerLogWrite::Conflict;
		case OwnerAnchorWrite::Denied: return OwnerLogWrite::Denied;
		case OwnerAnchorWrite::Failed: return OwnerLogWrite::Failed;
		default: fault_=true; return OwnerLogWrite::Uncertain;
		}
	}
};
}

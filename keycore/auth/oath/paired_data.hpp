#pragma once
#include "../secret/manager_vault_anchored_snapshot.hpp"
#include <type_traits>
namespace keycore {
// 一般データとOATHデータは別鍵で暗号化したまま、既存ペアLogのデータ側で一括確定する。
// この形式への既存データの自動変換は行わない。容量と最大スタックは製品構成ごとに検証する。
template<std::size_t GeneralN,std::size_t OathN> struct OathPairedData {
	using General=decltype(VaultDataImage<GeneralN>::bytes);
	using Oath=decltype(VaultDataImage<OathN>::bytes);
	using Image=std::array<std::uint8_t,8+General{}.size()+Oath{}.size()>;
	static bool valid(const Image& image){
		const std::array<std::uint8_t,8> magic{{'K','C','O','D',1,0,0,0}};
		if(!std::equal(magic.begin(),magic.end(),image.begin())){ return false; }
		const auto* g=image.data()+8; const auto* o=g+General{}.size();
		const auto get=[](const std::uint8_t* p){ std::uint32_t v=0; for(unsigned i=0;i<4;++i){ v|=std::uint32_t(p[i])<<(8*i); } return v; };
		const auto header=[](const std::uint8_t* p){ return p[0]=='K' && p[1]=='C' && p[2]=='V' && p[3]=='D' && p[4]==1; };
		return header(g) && header(o) && vault_data_detail::nonzero(g+5,16) && std::equal(g+5,g+21,o+5) && get(g+21) && get(o+21) && get(g+21)!=get(o+21) && get(g+25) && get(o+25) && get(g+29)==GeneralN && get(o+29)==OathN;
	}
	static bool encode(Image& out,const General& g,const Oath& o){
		Image candidate{{'K','C','O','D',1,0,0,0}};
		std::copy(g.begin(),g.end(),candidate.begin()+8); std::copy(o.begin(),o.end(),candidate.begin()+8+g.size());
		if(!valid(candidate)){ return false; } out=candidate; return true;
	}
	static bool decode(const Image& image,General& g,Oath& o){
		if(!valid(image)){ return false; }
		std::copy_n(image.begin()+8,g.size(),g.begin()); std::copy_n(image.begin()+8+g.size(),o.size(),o.begin()); return true;
	}
};
// 両Viewは同じペアLogを単一実行文脈で使用する。片側更新は他方と所有者画像を保持する。
template<class Pair,std::size_t GeneralN,std::size_t OathN,bool IsOath> class OathPairedDataView {
	using Codec=OathPairedData<GeneralN,OathN>;
	using PairImage=typename Pair::Payload;
	Pair& pair_;
	static constexpr std::size_t Offset=8+(IsOath?typename Codec::General{}.size():0);
public:
	using Payload=typename std::conditional<IsOath,typename Codec::Oath,typename Codec::General>::type;
	explicit OathPairedDataView(Pair& pair):pair_(pair){}
	OathPairedDataView(const OathPairedDataView&)=delete;
	OathPairedDataView& operator=(const OathPairedDataView&)=delete;
	OwnerLogState load(Payload& out){
		PairImage current; const auto state=pair_.load(current);
		if(state!=OwnerLogState::Ready){ return state; }
		if(!Codec::valid(current.data)){ return OwnerLogState::Fault; }
		std::copy_n(current.data.begin()+Offset,out.size(),out.begin()); return state;
	}
	template<class Guard> OwnerLogWrite append(const Payload* expected,const Payload& next,Guard guard){
		if(pair_.commitUncertain()){ return OwnerLogWrite::Uncertain; }
		if(!expected || !guard()){ return OwnerLogWrite::Denied; }
		PairImage current; const auto state=pair_.load(current);
		if(state==OwnerLogState::Fault){ return OwnerLogWrite::Failed; }
		if(state!=OwnerLogState::Ready){ return OwnerLogWrite::Conflict; }
		if(!Codec::valid(current.data)){ return OwnerLogWrite::Failed; }
		const auto begin=current.data.begin()+Offset;
		if(!std::equal(expected->begin(),expected->end(),begin)){ return OwnerLogWrite::Conflict; }
		// 同じ保存庫・レコードの次世代のみを受け付ける。
		if(!std::equal(expected->begin(),expected->begin()+25,next.begin())){ return OwnerLogWrite::Failed; }
		const auto generation=[](const Payload& p){ std::uint32_t v=0; for(unsigned i=0;i<4;++i){ v|=std::uint32_t(p[25+i])<<(8*i); } return v; };
		const auto before=generation(*expected); if(before==0xffffffffu || generation(next)!=before+1){ return OwnerLogWrite::Failed; }
		auto candidate=current; std::copy(next.begin(),next.end(),candidate.data.begin()+Offset);
		if(!Codec::valid(candidate.data)){ return OwnerLogWrite::Failed; }
		return pair_.append(&current,candidate,guard);
	}
};
template<std::size_t GeneralN,std::size_t OathN,std::size_t Count,class Pair,class Virgin,bool IsOath> using OathPairedSnapshotStore=vault_snapshot_detail::AnchoredStore<IsOath?OathN:GeneralN,Count,OathPairedDataView<Pair,GeneralN,OathN,IsOath>,Virgin>;
}

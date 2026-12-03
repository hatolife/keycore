#pragma once
#include <keymap_image.hpp>
#include <array>
#include <algorithm>
namespace keycore {
// バックエンドは独立した2スロットを所有し、ページ単位の書き込みを提供する。
// 作業バッファをインスタンスに保持するため、組込みでは静的に確保し単一の実行文脈から使用する。
template<std::size_t N,std::size_t Page> class StorageJournal {
	static_assert(N>0 && Page>=4,"invalid journal geometry");
	static constexpr std::size_t Body=((N+12+Page-1)/Page)*Page;
	using Bytes=std::array<std::uint8_t,Body>;
	using Marker=std::array<std::uint8_t,Page>;
	struct Record { bool valid=false; std::uint32_t generation=0; };
	Bytes body_{};
	Marker page_{};
	static bool committed(const Marker& m){
		if(m[0]!='C' || m[1]!='M' || m[2]!='I' || m[3]!='T'){ return false; }
		for(std::size_t i=4;i<m.size();++i){ if(m[i]!=0xff){ return false; } } return true;
	}
	template<class Backend> bool read(Backend& b,unsigned slot,Record& r){
		if(!b.read(slot,Body,page_.data(),Page) || !b.read(slot,0,body_.data(),Body)){ return false; }
		const auto* p=body_.data();
		r.valid=committed(page_) && p[0]=='K' && p[1]=='C' && p[2]=='J' && p[3]==1 && imageRead32(p+8+N)==keymapCrc(p,8+N);
		r.generation=imageRead32(p+4); return true;
	}
	static int latest(const Record& a,const Record& b){
		if(!a.valid){ if(b.valid){ return 1; } return -1; }
		if(!b.valid){ return 0; }
		const auto delta=b.generation-a.generation;
		if(delta==0 || delta==0x80000000u){ return -2; }
		if(delta<0x80000000u){ return 1; } return 0;
	}
public:
	static constexpr std::size_t slotBytes(){ return Body+Page; }
	using Payload=std::array<std::uint8_t,N>;
	template<class Backend> bool load(Backend& b,Payload& out){
		Record a,brec; if(!read(b,0,a) || !read(b,1,brec)){ return false; }
		const int slot=latest(a,brec); if(slot<0){ return false; }
		if(slot==0){ Record selected; if(!read(b,0,selected) || !selected.valid || selected.generation!=a.generation){ return false; } }
		std::copy_n(body_.begin()+8,N,out.begin()); return true;
	}
	// 古い有効スロットは消さず、書き込みと読み戻しが成功した後だけコミットマーカーを書く。
	template<class Backend> bool save(Backend& b,const Payload& data){
		Record a,brec; if(!read(b,0,a) || !read(b,1,brec)){ return false; }
		const int current=latest(a,brec); if(current==-2){ return false; }
		unsigned dest=0; std::uint32_t generation=0;
		if(current==0){ dest=1; generation=a.generation+1; }else if(current==1){ generation=brec.generation+1; }
		body_.fill(0xff); body_[0]='K'; body_[1]='C'; body_[2]='J'; body_[3]=1;
		imageWrite32(body_.data()+4,generation); std::copy(data.begin(),data.end(),body_.begin()+8);
		imageWrite32(body_.data()+8+N,keymapCrc(body_.data(),8+N));
		if(!b.erase(dest)){ return false; }
		for(std::size_t offset=0;offset<Body;offset+=Page){ if(!b.program(dest,offset,body_.data()+offset,Page)){ return false; } }
		for(std::size_t offset=0;offset<Body;offset+=Page){ if(!b.read(dest,offset,page_.data(),Page) || !std::equal(page_.begin(),page_.end(),body_.begin()+offset)){ return false; } }
		if(!b.read(dest,Body,page_.data(),Page)){ return false; }
		for(auto v:page_){ if(v!=0xff){ return false; } }
		page_[0]='C'; page_[1]='M'; page_[2]='I'; page_[3]='T'; if(!b.program(dest,Body,page_.data(),Page)){ return false; }
		Record result; return read(b,dest,result) && result.valid && result.generation==generation && std::equal(data.begin(),data.end(),body_.begin()+8);
	}
};
}

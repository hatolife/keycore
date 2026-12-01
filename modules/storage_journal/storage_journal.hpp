#pragma once
#include <keymap_image.hpp>
#include <array>
#include <algorithm>
namespace keycore {
// バックエンドは独立した2スロットを所有し、ページ単位の書き込みを提供する。
template<std::size_t N,std::size_t Page> class StorageJournal {
	static_assert(N>0 && Page>=4,"invalid journal geometry");
	static constexpr std::size_t Body=((N+12+Page-1)/Page)*Page;
	using Bytes=std::array<std::uint8_t,Body>;
	using Marker=std::array<std::uint8_t,Page>;
	struct Record { Bytes bytes{}; bool valid=false; std::uint32_t generation=0; };
	static Marker marker(){ Marker m; m.fill(0xff); m[0]='C'; m[1]='M'; m[2]='I'; m[3]='T'; return m; }
	template<class Backend> static bool read(Backend& b,unsigned slot,Record& r){
		Marker m{};
		if(!b.read(slot,Body,m.data(),m.size()) || !b.read(slot,0,r.bytes.data(),Body)){ return false; }
		const auto* p=r.bytes.data();
		r.valid=m==marker() && p[0]=='K' && p[1]=='C' && p[2]=='J' && p[3]==1 && imageRead32(p+8+N)==keymapCrc(p,8+N);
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
		const auto& r=slot==0?a:brec; std::copy_n(r.bytes.begin()+8,N,out.begin()); return true;
	}
	// 古い有効スロットは消さず、書き込みと読み戻しが成功した後だけコミットマーカーを書く。
	template<class Backend> bool save(Backend& b,const Payload& data){
		Record a,brec; if(!read(b,0,a) || !read(b,1,brec)){ return false; }
		const int current=latest(a,brec); if(current==-2){ return false; }
		unsigned dest=0; std::uint32_t generation=0;
		if(current==0){ dest=1; generation=a.generation+1; }else if(current==1){ generation=brec.generation+1; }
		Bytes body; body.fill(0xff); body[0]='K'; body[1]='C'; body[2]='J'; body[3]=1;
		imageWrite32(body.data()+4,generation); std::copy(data.begin(),data.end(),body.begin()+8);
		imageWrite32(body.data()+8+N,keymapCrc(body.data(),8+N));
		if(!b.erase(dest)){ return false; }
		for(std::size_t offset=0;offset<Body;offset+=Page){ if(!b.program(dest,offset,body.data()+offset,Page)){ return false; } }
		Bytes check{}; Marker m{};
		if(!b.read(dest,0,check.data(),Body) || check!=body || !b.read(dest,Body,m.data(),Page)){ return false; }
		for(auto v:m){ if(v!=0xff){ return false; } }
		m=marker(); if(!b.program(dest,Body,m.data(),Page)){ return false; }
		Record committed; return read(b,dest,committed) && committed.valid && committed.bytes==body;
	}
};
}

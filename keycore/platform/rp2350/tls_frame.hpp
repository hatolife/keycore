#pragma once
#include <algorithm>
#include <array>
#include <cstdint>
#include <cstddef>

namespace keycore { namespace rp2350 {
// 0130。NSとの共有領域を固定する。通常側にTLSの内部表現、ポインタ、証明書設定を渡さない。
using TlsFrame=std::array<std::uint8_t,1024>;
enum class TlsProgress:std::uint8_t { Denied, Receive, Advance, Complete };
struct TlsFrameCodec {
	using Byte=std::uint8_t;
	using Word=std::uint32_t;
	static constexpr std::size_t Header=16, Capacity=1024-Header;
	static Word number(const Byte* p){
		return Word(p[0]) | (Word(p[1])<<8) | (Word(p[2])<<16) | (Word(p[3])<<24);
	}
	static void put(Byte* p,Word n){
		for(unsigned i=0;i<4;++i){ p[i]=static_cast<Byte>(n>>(8*i)); }
	}
	static void tag(TlsFrame& frame,Byte kind,Word channel,Word step,std::size_t length){
		frame[0]='K'; frame[1]='T'; frame[2]=1; frame[3]=kind;
		put(frame.data()+4,channel); put(frame.data()+8,step);
		put(frame.data()+12,static_cast<Word>(length));
	}
	static bool pack(TlsFrame& frame,Word channel,Word step,const Byte* data,std::size_t n){
		frame={};
		if(!channel || !step || n>Capacity || (n && !data)){ return false; }
		tag(frame,1,channel,step,n);
		if(n){ std::copy_n(data,n,frame.begin()+Header); }
		return true;
	}
	static bool valid(const TlsFrame& frame,Word channel,Word step,std::size_t& n){
		n=0;
		const auto count=number(frame.data()+12);
		if(!channel || !step || frame[0]!='K' || frame[1]!='T' || frame[2]!=1 ||
			number(frame.data()+4)!=channel || number(frame.data()+8)!=step || count>Capacity ||
			!std::all_of(frame.begin()+Header+count,frame.end(),[](Byte b){ return !b; })){ return false; }
		n=count;
		return true;
	}
};
}}

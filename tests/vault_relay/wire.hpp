#pragma once
#include "cases.hpp"
#include "../../keycore/platform/rp2350/tls_frame.hpp"

namespace {
using namespace keycore::rp2350;
using Word=std::uint32_t;
using Byte=std::uint8_t;
constexpr char digits[]="0123456789abcdef";
char line[2*TlsFrameCodec::Capacity+4];
void writeLine(char kind,const Byte* bytes,unsigned length){
	CHECK(length<=TlsFrameCodec::Capacity);
	line[0]=kind;
	for(unsigned i=0;i<length;++i){
		line[1+2*i]=digits[bytes[i]>>4]; line[2+2*i]=digits[bytes[i]&15];
	}
	line[1+2*length]='\n'; line[2+2*length]=0;
	emit(line);
}
unsigned nibble(){
	const auto n=receiveChar();
	if(n>='0' && n<='9'){ return n-'0'; }
	CHECK(n>='a' && n<='f');
	return n-'a'+10;
}
unsigned octet(){
	const auto high=nibble();
	return high*16+nibble();
}
// 通常側の中継。TLSの秘密、HTTP解釈、認証の判定は含めない。
template<class Step> bool transfer(Word trial,TlsFrame& in,TlsFrame& out,Step call){
	const Word channel=0x12000000u+trial;
	const Byte code=static_cast<Byte>(trial);
	writeLine('B',&code,1);
	bool need=true;
	for(Word i=1;i<=8192;++i){
		in={};
		unsigned size=0;
		if(need){
			emit("R\n");
			size=octet()*256;
			size+=octet();
			CHECK(size<=TlsFrameCodec::Capacity);
			for(unsigned j=0;j<size;++j){ in[TlsFrameCodec::Header+j]=static_cast<Byte>(octet()); }
		}
		TlsFrameCodec::tag(in,1,channel,i,size);
		if(trial==Replay && i==2){ in[8]=1; }
		if(trial==Short){ in[15]=1; }
		out.fill(0xff);
		const auto status=call();
		if(status==TlsProgress::Denied){
			CHECK(out==TlsFrame{});
			emit("D\n"); return false;
		}
		std::size_t n=0;
		CHECK(TlsFrameCodec::valid(out,channel,i,n) && out[3]==static_cast<Byte>(status));
		if(n){ writeLine('T',out.data()+TlsFrameCodec::Header,n); }
		if(status==TlsProgress::Complete){
			CHECK(n && call()==TlsProgress::Denied && out==TlsFrame{});
			emit("C\n");
			return true;
		}
		CHECK(status==TlsProgress::Advance || status==TlsProgress::Receive);
		need=status==TlsProgress::Receive;
	}
	CHECK(false);
	return false;
}
}

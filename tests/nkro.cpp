#include <nkro.hpp>
#include <cstdlib>
#include <iostream>
using namespace keycore;
#define CHECK(x) do { if(!(x)){ std::cerr<<__LINE__<<": "<<#x<<'\n'; std::exit(1); } }while(false)
void testReport(){
	Hid hid; CHECK(nkroReport(hid)==NkroReport{});
	for(unsigned u=4;u<0xe0;++u){ hid.apply(key(static_cast<std::uint8_t>(u)),true); }
	hid.apply(key(4,0x81),true); hid.apply(key(0,0x80),true);
	auto r=nkroReport(hid); CHECK(r[0]==0x81 && r[1]==0xf0);
	for(std::size_t i=2;i<r.size();++i){ CHECK(r[i]==0xff); }
	const auto boot=bootKeyboardReport(hid); CHECK(boot[0]==0x81 && boot[1]==0);
	for(std::size_t i=2;i<boot.size();++i){ CHECK(boot[i]==1); }
	hid.apply(key(4,0x81),false); CHECK(nkroReport(hid)[0]==0x80 && nkroReport(hid)[1]==0xf0);
	hid.apply(key(0,0x80),false);
	for(unsigned u=4;u<0xe0;++u){ hid.apply(key(static_cast<std::uint8_t>(u)),false); }
	CHECK(nkroReport(hid)==NkroReport{});
	hid.apply(key(1),true); hid.apply(key(0xe0),true); CHECK(nkroReport(hid)==NkroReport{});
}
void testWire(){
	Hid hid; NkroReportQueue q; KeyboardWireReport wire;
	CHECK(!q.next(wire) && !wire.size); CHECK(q.protocol()==KeyboardProtocol::Report);
	hid.apply(key(4,2),true); q.push(nkroReport(hid)); hid.apply(key(5),true); q.push(nkroReport(hid));
	CHECK(q.next(wire) && wire.size==29 && wire.bytes[0]==2 && wire.bytes[1]==16);
	CHECK(q.select(KeyboardProtocol::Boot) && q.next(wire) && wire.size==8 && wire.bytes[0]==2 && wire.bytes[1]==0 && wire.bytes[2]==4 && wire.bytes[3]==5);
	q.pop(); CHECK(!q.front());
	for(unsigned u=6;u<11;++u){ hid.apply(key(static_cast<std::uint8_t>(u)),true); q.push(nkroReport(hid)); }
	CHECK(q.select(KeyboardProtocol::Report) && q.next(wire) && wire.size==29 && wire.bytes==nkroReport(hid));
	CHECK(q.select(KeyboardProtocol::Boot) && q.next(wire)); const auto boot=bootKeyboardReport(hid);
	for(std::size_t i=0;i<boot.size();++i){ CHECK(wire.bytes[i]==boot[i]); }
	CHECK(!q.select(static_cast<KeyboardProtocol>(2)) && q.protocol()==KeyboardProtocol::Boot);
	hid.apply(key(4,2),false); for(unsigned u=5;u<11;++u){ hid.apply(key(static_cast<std::uint8_t>(u)),false); } q.push(nkroReport(hid));
	q.resync(); CHECK(q.next(wire) && wire.size==8 && wire.bytes==NkroReport{}); q.pop(); CHECK(!q.next(wire));
	for(unsigned i=0;i<33;++i){ hid.apply(key(4),(i%2)==0); q.push(nkroReport(hid)); }
	CHECK(q.overflowed() && q.next(wire) && wire.bytes[2]==4); q.pop(); CHECK(!q.front());
}
// HID短項目を読み取り、レポートサイズ・IDなし・LED出力を検査する。
void testDescriptor(){
	unsigned bits=0,count=0,input=0,output=0;
	for(std::size_t i=0;i<sizeof(NkroReportDescriptor);){
		const auto prefix=NkroReportDescriptor[i++]; CHECK(prefix!=0xfe && (prefix&3)<3);
		const unsigned length=prefix&3; CHECK(i+length<=sizeof(NkroReportDescriptor)); unsigned value=0;
		for(unsigned j=0;j<length;++j){ value|=unsigned(NkroReportDescriptor[i++])<<(8*j); }
		switch(prefix&0xfc){ case 0x74: { bits=value; break; } case 0x94: { count=value; break; } case 0x80: { input+=bits*count; break; } case 0x90: { output+=bits*count; break; } case 0x84: { CHECK(false); break; } default: { break; } }
	}
	CHECK(input==29*8 && output==8);
}
int main(){ testReport(); testWire(); testDescriptor(); }

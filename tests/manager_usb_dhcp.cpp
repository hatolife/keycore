#include "manager_usb_dhcp.hpp"
#include <cstdlib>
#include <iostream>
#include <array>
using namespace keycore;
#define CHECK(x) do { if(!(x)){ std::cerr<<__LINE__<<": "<<#x<<'\n'; std::exit(1); } }while(false)
void testDhcp(){
	std::array<std::uint8_t,576> in{}; std::array<std::uint8_t,300> out{};
	const std::uint8_t server[]={192,168,7,1},client[]={192,168,7,2},mask[]={255,255,255,252};
	auto setup=[&](){ in.fill(0); in[0]=1; in[1]=1; in[2]=6; in[4]=42; in[28]=2; in[33]=9; in[236]=99; in[237]=130; in[238]=83; in[239]=99; in[240]=53; in[241]=1; in[242]=1; in[243]=255; };
	auto reply=[&](std::size_t n=300){ return ManagerUsbDhcp::reply(in.data(),n,server,client,mask,out.data(),out.size()); };
	setup(); CHECK(reply()); CHECK(out[0]==2 && out[4]==42 && out[10]==128 && out[28]==2 && out[33]==9 && out[242]==2 && !std::memcmp(out.data()+16,client,4));
	unsigned count=0; for(std::size_t i=240;out[i]!=255;){ const auto code=out[i++]; const auto n=out[i++]; CHECK(code==53 || code==54 || code==51 || code==1); CHECK(i+n<out.size()); i+=n; ++count; } CHECK(count==4);
	for(std::size_t n=0;n<244;++n){ CHECK(!reply(n)); } CHECK(!reply(577));
	in[242]=3; in[243]=50; in[244]=4; std::memcpy(in.data()+245,client,4); in[249]=54; in[250]=4; std::memcpy(in.data()+251,server,4); in[255]=255;
	CHECK(reply() && out[242]==5); in[254]=99; CHECK(!reply()); in[254]=1; in[248]=99; CHECK(!reply()); in[248]=2;
	for(std::size_t n=244;n<256;++n){ CHECK(!reply(n)); }
	setup(); in[242]=3; std::memcpy(in.data()+12,client,4); CHECK(reply() && out[242]==5);
	setup(); in[243]=53; in[244]=1; in[245]=1; in[246]=255; CHECK(!reply());
	setup(); in[243]=52; in[244]=1; in[245]=1; in[246]=255; CHECK(!reply());
	setup(); in[243]=0; in[244]=255; CHECK(reply());
	for(unsigned offset:{0u,1u,2u,3u,24u,28u,236u,241u}){ setup(); in[offset]^=1; CHECK(!reply()); }
	setup(); in[243]=12; in[244]=255; CHECK(!reply(250));
	setup(); CHECK(!ManagerUsbDhcp::reply(in.data(),300,server,client,mask,out.data(),299));
	// 決定的変異入力で境界外アクセスを検査する。
	std::uint32_t state=1; for(unsigned i=0;i<10000;++i){ setup(); state=state*1664525u+1013904223u; in[240+state%336]=static_cast<std::uint8_t>(state>>24); state=state*1664525u+1013904223u; reply(state%577); }
}
int main(){ testDhcp(); std::cout<<"manager USB DHCP tests PASS\n"; }

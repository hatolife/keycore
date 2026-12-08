#include <transport.hpp>
#include <cstdlib>
#include <iostream>
#include <vector>
using namespace keycore;
#define CHECK(x) do { if(!(x)){ std::cerr<<__LINE__<<": "<<#x<<'\n'; std::exit(1); } }while(false)
using Frame=SplitFrame<22>;
void testWire(){
	Frame f,out; f.kind=SplitKind::State; f.rawReleased=true;
	CHECK(Frame::decode(f.encode(),out) && out.version==1 && !out.rawReleased);
	f.version=2; auto w=f.encode(); CHECK(w[2]==2 && w[3]==0x82 && Frame::decode(w,out) && out.rawReleased);
	f.keys[0]=true; CHECK(!Frame::decode(f.encode(),out)); f.keys[0]=false;
	auto fix=[](Frame::Wire& x){ const auto crc=splitCrc(x.data(),x.size()-2); x[x.size()-2]=crc&255; x.back()=crc>>8; };
	w[2]=1; fix(w); CHECK(!Frame::decode(w,out)); w[2]=2; w[3]=0x81; fix(w); CHECK(!Frame::decode(w,out)); w[3]=0x42; fix(w); CHECK(!Frame::decode(w,out)); w[2]=4; w[3]=2; fix(w); CHECK(!Frame::decode(w,out));
}
void testPort(){
	SplitMasterPort<22> master(22,5,10,30,0xfffffffeu,true); SplitSlavePort<22> slave(5); Frame::Keys keys{};
	std::vector<std::uint8_t> wire; auto write=[&](std::uint8_t b){ wire.push_back(b); return true; }; auto drained=[](){ return true; }; auto emit=[](Event){};
	auto exchange=[&](std::uint32_t now,bool raw){ CHECK(master.poll(now)); CHECK(!master.remoteRawReleased(now)); CHECK(master.transmit(write,drained,32)); CHECK(wire[2]==2); for(auto b:wire){ slave.receive(b,keys,now+1,raw); } wire.clear(); CHECK(slave.transmit(write,drained,32)); for(auto b:wire){ master.receive(b,now+2,emit); } wire.clear(); };
	exchange(0xfffffff0u,true); CHECK(master.remoteRawReleased(0xfffffff2u) && master.remoteRawReleased(0xdu)); CHECK(!master.remoteRawReleased(0xeu));
	exchange(0x10u,false); CHECK(master.remoteReleased(0x12u) && !master.remoteRawReleased(0x12u)); keys[21]=true; exchange(0x13u,true); CHECK(!master.remoteReleased(0x15u) && !master.remoteRawReleased(0x15u));
	keys[21]=false; exchange(0x16u,true); CHECK(master.remoteRawReleased(0x18u)); master.reset(); CHECK(!master.remoteRawReleased(0x18u));
	SplitMaster<22> legacy(22,10,30), safety(22,10,30,0,true); Frame req,reply; CHECK(legacy.poll(0,req) && req.version==1); reply.kind=SplitKind::State; reply.sequence=req.sequence; reply.version=2; reply.rawReleased=true; CHECK(!legacy.receive(reply,1,emit)); CHECK(safety.poll(0,req) && req.version==2); reply.version=1; reply.rawReleased=false; CHECK(!safety.receive(reply,1,emit)); CHECK(!safety.remoteRawReleased(1)); reply.version=2; reply.rawReleased=true; CHECK(safety.receive(reply,2,emit) && safety.remoteRawReleased(2)); CHECK(!safety.receive(reply,3,emit) && !safety.remoteRawReleased(3));
}
int main(){ testWire(); testPort(); std::cout<<"split raw release PASS\n"; }

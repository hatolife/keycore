#include <protocol.hpp>
#include <vector>
#include <cstdlib>
#include <iostream>
using namespace keycore;
#define CHECK(x) do { if(!(x)){ std::cerr<<__LINE__<<": "<<#x<<'\n'; std::exit(1); } }while(false)
using Frame=SplitFrame<22>;
void testWire(){
	CHECK(splitCrc(reinterpret_cast<const uint8_t*>("123456789"),9)==0x29b1);
	Frame f; f.kind=SplitKind::State; f.sequence=0xdeadbeefu; f.keys[0]=f.keys[21]=true;
	const auto wire=f.encode(); CHECK(wire.size()==15); Frame out; CHECK(Frame::decode(wire,out)); CHECK(out.kind==f.kind && out.sequence==f.sequence && out.keys==f.keys);
	for(std::size_t i=0;i<wire.size();++i){ auto bad=wire; bad[i]^=1; CHECK(!Frame::decode(bad,out)); }
	auto bad=wire; bad[12]|=0x80; auto crc=splitCrc(bad.data(),bad.size()-2); bad[13]=crc&255; bad[14]=crc>>8; CHECK(!Frame::decode(bad,out));
	SplitReader<22> reader; unsigned found=0;
	for(uint8_t v:{0x12,0x4b,0x00}){ CHECK(!reader.push(v,out)); }
	for(auto v:bad){ CHECK(!reader.push(v,out)); }
	for(auto v:wire){ if(reader.push(v,out)){ ++found; } } CHECK(found==1 && out.keys==f.keys);
}
void testConfigWire(){
	Frame req,out; req.version=3; req.debounceMs=5; req.sequence=42; CHECK(Frame::decode(req.encode(),out) && out.debounceMs==5 && out.version==3 && out.keys==Frame::Keys{});
	for(unsigned term:{0u,101u}){ req.debounceMs=term; CHECK(!Frame::decode(req.encode(),out)); }
	req.debounceMs=100; auto bad=req.encode(); bad[11]=1; auto crc=splitCrc(bad.data(),bad.size()-2); bad[13]=crc&255; bad[14]=crc>>8; CHECK(!Frame::decode(bad,out));
	SplitMaster<22> master(22,10,30,0,true); auto emit=[](Event){};
	CHECK(master.poll(10,req,5) && req.version==3 && req.debounceMs==5);
	Frame reply; reply.kind=SplitKind::State; reply.sequence=req.sequence; reply.version=2; reply.rawReleased=true;
	CHECK(!master.receive(reply,11,emit) && !master.remoteRawReleased(11));
	reply.version=3; CHECK(master.receive(reply,12,emit) && master.remoteRawReleased(12));
	CHECK(master.poll(13,req,0) && req.version==2 && !master.remoteRawReleased(13));
	reply.sequence=req.sequence; CHECK(!master.receive(reply,14,emit)); reply.version=2; CHECK(master.receive(reply,15,emit) && master.remoteRawReleased(15));
	SplitMaster<22> legacy(22,10,30); CHECK(!legacy.poll(0,req,5)); SplitMaster<4> small(0,10,30,0,true); SplitFrame<4> smallReq; CHECK(!small.poll(0,smallReq,5));
}
void testMaster(){
	SplitMaster<22> master(22,10,30,0xfffffffeu); Frame req,res; std::vector<Event> events; auto emit=[&](Event e){ events.push_back(e); };
	CHECK(master.poll(0xfffffff0u,req) && req.sequence==0xffffffffu); CHECK(!master.poll(0xfffffff1u,req));
	res.kind=SplitKind::State; res.sequence=req.sequence-1; res.keys[21]=true; CHECK(!master.receive(res,0xfffffff2u,emit));
	res.sequence=req.sequence; CHECK(master.receive(res,0xfffffff3u,emit)); CHECK(events.size()==1 && events[0].key==43 && events[0].down);
	CHECK(!master.receive(res,0xfffffff4u,emit)); CHECK(master.poll(0xfffffff5u,req) && req.sequence==0); res.sequence=0;
	CHECK(!master.receive(res,1,emit)); master.tick(0x10u,emit); CHECK(events.size()==1); master.tick(0x11u,emit); CHECK(events.size()==2 && events[1].cancel && !events[1].down);
	CHECK(master.poll(18,req)); res.sequence=req.sequence; CHECK(master.receive(res,19,emit)); CHECK(events.size()==3 && events[2].down);
}
int main(){ testWire(); testConfigWire(); testMaster(); std::cout<<"split protocol tests PASS\n"; }

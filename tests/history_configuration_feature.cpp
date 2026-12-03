#include <history_configuration_feature.hpp>
#include <transaction_feature.hpp>
#include <cstdlib>
#include <iostream>
using namespace keycore;
#define CHECK(x) do { if(!(x)){ std::cerr<<__LINE__<<": "<<#x<<'\n'; std::exit(1); } }while(false)
template<std::size_t Bytes=1952> struct FakeRuntime {
	using Image=std::array<std::uint8_t,Bytes>;
	using Legacy=std::array<std::uint8_t,896>;
	Image current{};
	unsigned calls=0;
	FakeRuntime(){ current[0]=1; }
	bool capture(Legacy&,Image& out) const{ out=current; return true; }
	bool valid(const Image& image) const{ return image[0]==1 && image.back()==0; }
	bool matchesCaptured(const Image& image) const{ return current==image; }
	bool apply(const Image& image,std::uint32_t,bool allowed,bool idle){ CHECK(allowed && idle); current=image; ++calls; return true; }
};
using Runtime=FakeRuntime<>;
struct Fixture {
	std::array<Action,220> actions{};
	DynamicKeymap map{actions.data(),44,5}; Configuration config{map,7};
	KeymapTransaction<220> keys{map,7,100}; TransactionFeature<220> normal{config,keys};
	Runtime runtime; Runtime::Legacy scratch{};
	HistoryConfigurationFeature<decltype(normal),Runtime> feature{normal,runtime,scratch,7,100};
	Runtime::Image candidate=runtime.current;
	std::uint8_t seq=0;
	std::uint32_t session=1,now=10;
	bool allowed=true,idle=true;
	Fixture(){ candidate[40]=4; candidate[950]=5; }
	ConfigPacket request(std::uint8_t op){ ConfigPacket p{}; p[0]=1; p[1]=op; p[2]=++seq; return p; }
	ConfigPacket exchange(ConfigPacket p){ ConfigPacket r{}; CHECK(feature.set(p.data(),p.size(),session,now,allowed,idle)); CHECK(feature.get(r.data(),r.size())==r.size() && r[0]==1 && r[1]==p[1] && r[2]==p[2]); if(r[3]){ CHECK(std::all_of(r.begin()+4,r.end(),[](std::uint8_t v){ return !v; })); } return r; }
	std::uint8_t begin(std::uint8_t op=30,std::uint32_t size=1952){ auto p=request(op); imageWrite32(p.data()+4,7); imageWrite32(p.data()+8,size); return exchange(p)[3]; }
	std::uint8_t chunk(std::size_t off){ auto p=request(31); imageWrite32(p.data()+4,static_cast<std::uint32_t>(off)); std::copy_n(candidate.data()+off,8,p.data()+8); return exchange(p)[3]; }
	void transfer(){ for(std::size_t i=0;i<candidate.size();i+=8){ CHECK(chunk(i)==0); } }
	std::uint8_t op(std::uint8_t code){ return exchange(request(code))[3]; }
};
void testExclusive(){
	Fixture f; CHECK(f.begin(5,896)==0 && f.keys.active() && f.feature.active());
	CHECK(f.begin()==5 && f.op(32)==5 && f.keys.active()); CHECK(f.op(8)==0 && !f.feature.active());
	CHECK(f.begin()==0 && f.feature.active() && !f.keys.active());
	std::array<std::uint8_t,4> baseline{}; CHECK(!f.feature.prepareSet(f.request(3),baseline) && !f.feature.prepareCommit(7));
	for(auto op:{3u,5u,7u,11u,13u,15u,16u}){ CHECK(f.op(static_cast<std::uint8_t>(op))==5 && f.feature.active()); }
	CHECK(f.op(33)==0 && !f.feature.active() && !f.runtime.calls);
	CHECK(f.op(3)==0 && f.begin(5,896)==0 && f.op(8)==0);
}
void testComplete(){
	Fixture f; const auto before=f.runtime.current; CHECK(f.begin()==0 && !f.feature.prepareCommit(32)); f.transfer();
	CHECK(f.feature.prepareCommit(32) && f.feature.verifyCommit(32) && f.runtime.current==before);
	CHECK(f.op(32)==0 && !f.feature.active() && f.runtime.current==f.candidate && f.runtime.calls==1);
	CHECK(f.op(32)==8 && f.runtime.calls==1);
}
void testRejected(){
	for(unsigned kind=0;kind<8;++kind){
		Fixture f; auto& h=f.feature; const auto before=f.runtime.current; CHECK(f.begin()==0);
		if(kind==0){ CHECK(f.chunk(8)==2); }
		if(kind==1){ auto p=f.request(32); p[4]=1; CHECK(f.exchange(p)[3]==2); }
		if(kind==2){ ++f.session; CHECK(f.op(32)==8); }
		if(kind==3){ f.allowed=false; h.tick(f.session,f.now,false,true); }
		if(kind==4){ f.idle=false; h.tick(f.session,f.now,true,false); }
		if(kind==5){ f.now+=100; h.tick(f.session,f.now,true,true); }
		if(kind==6){ auto p=f.request(31); p[0]=2; CHECK(f.exchange(p)[3]==1); }
		if(kind==7){ auto p=f.request(31); imageWrite32(p.data()+4,1952); CHECK(f.exchange(p)[3]==2); }
		CHECK(!h.active() && f.runtime.current==before && !f.runtime.calls);
	}
	Fixture f; CHECK(f.begin()==0); f.transfer(); CHECK(f.feature.prepareCommit(32)); f.runtime.current[950]=7;
	CHECK(!f.feature.verifyCommit(32) && f.op(32)==7 && !f.runtime.calls && f.runtime.current[950]==7);
}
void testOutstanding(){
	Fixture f; CHECK(f.begin()==0); auto p=f.request(31); CHECK(f.feature.set(p.data(),p.size(),f.session,f.now,true,true));
	CHECK(!f.feature.set(p.data(),p.size(),f.session,f.now,true,true) && !f.feature.active());
	ConfigPacket r{}; CHECK(!f.feature.get(r.data(),r.size()) && !f.runtime.calls); CHECK(f.begin()==0);
}
void testPartialFinal(){
	Fixture f; FakeRuntime<20> runtime; FakeRuntime<20>::Legacy scratch{};
	HistoryConfigurationFeature<decltype(f.normal),FakeRuntime<20>> feature(f.normal,runtime,scratch,7,100);
	auto exchange=[&](ConfigPacket p){ ConfigPacket r{}; CHECK(feature.set(p.data(),p.size(),1,10,true,true)); CHECK(feature.get(r.data(),r.size())==r.size()); return r[3]; };
	auto begin=f.request(30); imageWrite32(begin.data()+4,7); imageWrite32(begin.data()+8,20);
	for(bool invalid:{true,false}){
		CHECK(exchange(begin)==0);
		for(unsigned off=0;off<20;off+=8){ auto p=f.request(31); imageWrite32(p.data()+4,off); if(!off){ p[8]=1; } if(off==16){ p[8]=9; if(invalid){ p[12]=1; } } CHECK(exchange(p)==(off==16 && invalid?2:0)); }
		if(invalid){ CHECK(!feature.active() && !runtime.calls); }
		else{ CHECK(feature.prepareCommit(32) && exchange(f.request(32))==0 && runtime.current[16]==9 && runtime.calls==1); }
	}
}
int main(){ testExclusive(); testComplete(); testRejected(); testOutstanding(); testPartialFinal(); std::cout<<"history configuration feature PASS\n"; }

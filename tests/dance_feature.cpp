#include <dance_feature.hpp>
#include <dance_table.hpp>
#include <cstdlib>
#include <iostream>
using namespace keycore;
#define CHECK(x) do { if(!(x)){ std::cerr<<__LINE__<<": "<<#x<<'\n'; std::exit(1); } }while(false)
struct Store {
	DanceTable<2> table;
	std::size_t danceCount() const{ return table.count(); }
	bool exportDanceImage(const DynamicKeymap& map,std::uint8_t* out,std::size_t size) const{ return table.save(map,7,out,size); }
	bool applyDanceImage(const DynamicKeymap& map,const std::uint8_t* in,std::size_t size,std::uint32_t,bool allowed,bool idle){ return table.apply(map,7,in,size,allowed,idle); }
};
void testFeature(){
	Action actions[4]{}; DynamicKeymap map(actions,2,2); Configuration cfg(map,7); KeymapTransaction<4> normal(map,7,100); Store store; DanceFeature<4,2,Store> feature(cfg,normal,map,store,7,100);
	DanceEntry entry{1,0,{{key(4),key(5),{}},key(6),2}};
	std::array<std::uint8_t,48> image{}; CHECK(saveDanceImage(map,7,&entry,1,image.data(),image.size()));
	std::uint8_t seq=0; std::uint32_t session=3,now=0; bool allowed=true,idle=true;
	auto request=[&](std::uint8_t op){ ConfigPacket p{}; p[0]=1; p[1]=op; p[2]=++seq; return p; };
	auto exchange=[&](ConfigPacket p){ ConfigPacket r{}; CHECK(feature.set(p.data(),p.size(),session,now,allowed,idle)); CHECK(feature.get(r.data(),r.size())==r.size() && r[0]==1 && r[1]==p[1] && r[2]==p[2]); CHECK(feature.get(r.data(),r.size())==0); return r; };
	auto begin=[&](std::uint8_t op,std::size_t size){ auto p=request(op); imageWrite32(p.data()+4,7); imageWrite32(p.data()+8,static_cast<std::uint32_t>(size)); return exchange(p)[3]; };
	auto send=[&](std::size_t offset){ auto p=request(14); imageWrite32(p.data()+4,static_cast<std::uint32_t>(offset)); std::copy_n(image.data()+offset,8,p.data()+8); return exchange(p)[3]; };
	CHECK(exchange(request(1))[3]==0); auto info=exchange(request(11)); CHECK(info[3]==0 && imageRead32(info.data()+4)==16 && imageRead32(info.data()+8)==2 && imageRead32(info.data()+12)==7);
	allowed=false; CHECK(begin(13,image.size())==4); allowed=true; idle=false; CHECK(begin(13,image.size())==5); idle=true;
	CHECK(begin(5,32)==0 && normal.active()); CHECK(begin(13,image.size())==5 && normal.active()); CHECK(exchange(request(8))[3]==0 && !normal.active());
	CHECK(begin(13,image.size())==0); CHECK(begin(5,32)==5 && !normal.active()); CHECK(exchange(request(11))[3]==5); CHECK(exchange(request(15))[3]==2 && store.danceCount()==0);
	CHECK(begin(13,image.size())==0); CHECK(send(0)==0); ++session; CHECK(send(8)==8 && store.danceCount()==0);
	CHECK(begin(13,image.size())==0); CHECK(send(0)==0); allowed=false; CHECK(send(8)==4 && store.danceCount()==0); allowed=true;
	CHECK(begin(13,image.size())==0); now=100; CHECK(send(0)==6 && store.danceCount()==0);
	CHECK(begin(13,image.size())==0); for(std::size_t i=0;i<image.size();i+=8){ CHECK(send(i)==0); } CHECK(exchange(request(15))[3]==0 && store.danceCount()==1); CHECK(exchange(request(15))[3]==8);
	info=exchange(request(11)); CHECK(info[3]==0 && imageRead32(info.data()+4)==image.size());
	for(std::size_t i=0;i<image.size();i+=8){ auto p=request(12); imageWrite32(p.data()+4,static_cast<std::uint32_t>(i)); auto r=exchange(p); CHECK(r[3]==0 && imageRead32(r.data()+4)==i && std::equal(r.begin()+8,r.end(),image.begin()+i)); }
	++session; CHECK(exchange(request(12))[3]==2);
	CHECK(begin(13,image.size())==0); auto p=request(14); std::copy_n(image.data(),8,p.data()+8); CHECK(feature.set(p.data(),p.size(),session,now,allowed,idle)); CHECK(!feature.set(p.data(),p.size(),session,now,allowed,idle)); CHECK(exchange(request(15))[3]==8 && store.danceCount()==1);
}
int main(){ testFeature(); std::cout<<"dance feature tests PASS\n"; }

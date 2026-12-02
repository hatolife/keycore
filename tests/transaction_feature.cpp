#include <transaction_feature.hpp>
#include <cstdlib>
#include <iostream>
using namespace keycore;
#define CHECK(x) do { if(!(x)){ std::cerr<<__LINE__<<": "<<#x<<'\n'; std::exit(1); } }while(false)
void testFeature(){
	constexpr std::uint32_t board=0x5049434f; Action live[3]{key(4)},target[3]{key(5),key(6),key(7)}; DynamicKeymap map(live,3,1),next(target,3,1); Configuration config(map,board); KeymapTransaction<3> tx(map,board,100); TransactionFeature<3> feature(config,tx);
	std::array<std::uint8_t,tx.imageSize()> image{}; CHECK(saveKeymap(next,board,image.data(),image.size())); ConfigPacket req{},res{}; std::uint32_t now=0,session=1; bool allowed=true,idle=true;
	auto exchange=[&](){ req[0]=1; ++req[2]; CHECK(feature.set(req.data(),req.size(),session,now,allowed,idle)); CHECK(feature.get(res.data(),res.size())==16); CHECK(res[0]==1 && res[1]==req[1] && res[2]==req[2]); CHECK(!feature.get(res.data(),res.size())); return res[3]; };
	auto op=[&](std::uint8_t v){ req={}; req[1]=v; };
	auto begin=[&](){ op(5); imageWrite32(req.data()+4,board); imageWrite32(req.data()+8,image.size()); return exchange(); };
	auto chunk=[&](std::size_t off){ op(6); imageWrite32(req.data()+4,off); std::copy_n(image.begin()+off,std::min<std::size_t>(8,image.size()-off),req.begin()+8); return exchange(); };
	auto complete=[&](){ for(std::size_t i=0;i<image.size();i+=8){ CHECK(chunk(i)==0); } };
	allowed=false; CHECK(begin()==4); allowed=true; CHECK(begin()==0); CHECK(chunk(0)==0); op(3); encodeAction(req.data()+8,key(9)); CHECK(exchange()==5); CHECK(live[0].usage==4); op(7); CHECK(exchange()==2); CHECK(live[0].usage==4);
	CHECK(begin()==0); CHECK(chunk(0)==0); CHECK(chunk(0)==2); op(7); CHECK(exchange()==8);
	CHECK(begin()==0); complete(); feature.reset(); op(7); CHECK(exchange()==8 && live[0].usage==4);
	CHECK(begin()==0); complete(); feature.tick(session,now,false,true); op(7); CHECK(exchange()==8 && live[0].usage==4);
	CHECK(begin()==0); complete(); ++session; op(7); CHECK(exchange()==4 && live[0].usage==4);
	CHECK(begin()==0); complete(); op(7); ++now; CHECK(exchange()==0 && live[0].usage==5 && live[2].usage==7);
	CHECK(begin()==0); CHECK(chunk(0)==0); CHECK(chunk(8)==0); CHECK(chunk(16)==0); op(6); imageWrite32(req.data()+4,24); std::copy_n(image.begin()+24,4,req.begin()+8); req[12]=1; CHECK(exchange()==2);
	CHECK(begin()==0); op(8); CHECK(exchange()==0); op(7); CHECK(exchange()==8);
	CHECK(begin()==0); op(6); req[0]=1; CHECK(feature.set(req.data(),16,session,now,true,true)); CHECK(feature.set(req.data(),16,session,now,true,true)); CHECK(feature.get(res.data(),16)==16 && res[3]==5); CHECK(!tx.active());
	op(4); CHECK(exchange()==0 && imageRead32(res.data()+8)==board);
}
int main(){ testFeature(); std::cout<<"transaction feature tests PASS\n"; }

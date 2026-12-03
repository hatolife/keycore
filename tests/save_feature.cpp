#include <save_feature.hpp>
#include <cstdlib>
#include <iostream>
using namespace keycore;
#define CHECK(x) do { if(!(x)){ std::cerr<<__LINE__<<": "<<#x<<'\n'; std::exit(1); } }while(false)
using Journal=StorageJournal<24,16>;
struct Flash {
	std::array<std::array<std::uint8_t,Journal::slotBytes()>,2> slots;
	unsigned erases=0;
	bool fail=false;
	Flash(){ for(auto& s:slots){ s.fill(0xff); } }
	bool read(unsigned s,std::size_t off,std::uint8_t* p,std::size_t n){ CHECK(s<2 && off+n<=slots[s].size()); std::copy_n(slots[s].begin()+off,n,p); return true; }
	bool erase(unsigned s){ ++erases; if(fail){ return false; } slots[s].fill(0xff); return true; }
	bool program(unsigned s,std::size_t off,const std::uint8_t* p,std::size_t n){ CHECK(s<2 && n==16 && off%16==0 && off+n<=slots[s].size()); for(std::size_t i=0;i<n;++i){ CHECK((slots[s][off+i]&p[i])==p[i]); slots[s][off+i]&=p[i]; } return true; }
};
void testSaveFeature(){
	constexpr std::uint32_t board=7; Flash flash; Action a[2]{key(4),key(5)}, b[2]{}; DynamicKeymap map(a,2,1), restored(b,2,1);
	KeymapStore<2,16,Flash> store(flash,board); DeferredSave<2,decltype(store)> save(map,store,board,100); Configuration config(map,board); KeymapTransaction<2> tx(map,board,100); SaveFeature<2,decltype(store)> feature(config,tx,save,board);
	std::uint32_t session=1,now=0; bool allowed=true,idle=true; ConfigPacket p{},r{};
	auto op=[&](std::uint8_t code,std::uint32_t token){ p={}; p[0]=1; p[1]=code; p[2]=42; imageWrite32(p.data()+4,board); imageWrite32(p.data()+8,token); };
	auto set=[&](){ return feature.set(p.data(),p.size(),session,now,allowed,idle); };
	auto get=[&](){ CHECK(feature.get(r.data(),r.size(),session)==16); CHECK(r[0]==1 && r[1]==p[1] && r[2]==p[2]); CHECK(!feature.get(r.data(),r.size(),session)); };
	auto exchange=[&](){ CHECK(set()); get(); return r[3]; };
	auto tick=[&](bool execute){ feature.tick(session,now,allowed,idle,execute); };
	auto status=[&](std::uint32_t token,unsigned expected){ op(10,token); CHECK(exchange()==0 && imageRead32(r.data()+8)==token && r[12]==expected); };
	allowed=false; op(9,1); CHECK(exchange()==0 && r[12]==4); allowed=true; CHECK(exchange()==0 && r[12]==4); CHECK(flash.erases==0);
	op(9,2); CHECK(set()); tick(true); CHECK(flash.erases==0); get(); CHECK(r[12]==1); tick(false); CHECK(flash.erases==0);
	op(5,24); CHECK(exchange()==5 && !tx.active()); p={}; p[0]=1; p[1]=3; encodeAction(p.data()+8,key(9)); CHECK(exchange()==5 && a[0].usage==4);
	status(2,1); tick(true); status(2,2); CHECK(flash.erases==1 && store.restore(restored) && b[0].usage==4);
	op(9,2); CHECK(exchange()==0 && r[12]==2); tick(true); CHECK(flash.erases==1); op(9,1); CHECK(exchange()==2);
	op(9,3); CHECK(exchange()==0); tick(true); status(3,3); CHECK(flash.erases==1);
	op(5,24); CHECK(exchange()==0 && tx.active()); op(9,4); CHECK(exchange()==5 && tx.active()); p={}; p[0]=1; p[1]=8; CHECK(exchange()==0 && !tx.active());
	op(9,4); CHECK(exchange()==0); allowed=false; tick(true); allowed=true; status(4,4); CHECK(flash.erases==1);
	op(9,5); CHECK(exchange()==0); now=100; tick(true); status(5,6); CHECK(flash.erases==1);
	op(9,6); CHECK(exchange()==0); CHECK(map.set(0,0,key(8))); tick(true); status(6,7); CHECK(flash.erases==1);
	op(9,7); CHECK(set()); ++session; CHECK(feature.get(r.data(),r.size(),session)==0); tick(true); op(10,7); CHECK(exchange()==8 && flash.erases==1);
	op(9,1); CHECK(set()); CHECK(!set()); tick(true); CHECK(flash.erases==1); status(1,0); op(9,1); CHECK(exchange()==0 && r[12]==0); tick(true); CHECK(flash.erases==1);
	op(9,2); CHECK(exchange()==0); flash.fail=true; tick(true); status(2,9); CHECK(flash.erases==2); tick(true); CHECK(flash.erases==2 && store.restore(restored) && b[0].usage==4);
	op(9,3); p[12]=2; CHECK(exchange()==2); op(9,3); p[4]=8; CHECK(exchange()==2);
	// 新規予約専用要求では過去の結果や進行中の予約を返さない。
	op(9,2); p[12]=1; CHECK(exchange()==2 && r[12]==0);
	op(9,3); p[12]=1; CHECK(exchange()==0 && r[12]==1);
	op(9,3); p[12]=1; CHECK(exchange()==2 && r[12]==0);
	op(9,4); p[12]=1; CHECK(exchange()==5 && r[12]==0);
	op(10,3); p[12]=1; CHECK(exchange()==2); status(3,1);
	CHECK(flash.erases==2);
}
int main(){ testSaveFeature(); std::cout<<"save feature tests PASS\n"; }

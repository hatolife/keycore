#include <history_configuration_transaction.hpp>
#include <cstdlib>
#include <iostream>
using namespace keycore;
#define CHECK(x) do { if(!(x)){ std::cerr<<__LINE__<<": "<<#x<<'\n'; std::exit(1); } }while(false)
// 実製品と同じ画像寸法を使い、Runtime境界での全件反映と失敗を模擬する。
struct Runtime {
	using Image=std::array<std::uint8_t,1952>;
	using Legacy=std::array<std::uint8_t,896>;
	Image current{};
	bool captureAllowed=true,applyAllowed=true;
	unsigned calls=0;
	Runtime(){ current[0]=1; }
	bool capture(Legacy&,Image& out) const{ out=current; return captureAllowed; }
	bool valid(const Image& image) const{ return image[0]==1 && image.back()==0; }
	bool matchesCaptured(const Image& image) const{ return current==image; }
	bool apply(const Image& image,std::uint32_t,bool allowed,bool idle){ ++calls; if(!applyAllowed || !allowed || !idle){ return false; } current=image; return true; }
};
using R=TransactionResult;
struct Fixture {
	Runtime runtime;
	Runtime::Legacy scratch{};
	HistoryConfigurationTransaction<Runtime> tx{runtime,7,100};
	Runtime::Image candidate=runtime.current;
	Fixture(){ candidate[32]=4; candidate[950]=5; }
	R begin(std::uint32_t now=10){ return tx.begin(7,candidate.size(),1,now,true,true,scratch); }
	void transfer(std::uint32_t now=10){
		for(std::size_t i=0;i<candidate.size();i+=8){ CHECK(tx.append(i,candidate.data()+i,8,1,now,true,true)==R::Ok); }
	}
	R commit(std::uint32_t now=11){ return tx.commit(1,now,true,true); }
};
void testApply(){
	Fixture f; const auto before=f.runtime.current;
	CHECK(f.begin()==R::Ok && f.tx.active() && !f.tx.readyToCommit());
	CHECK(f.begin()==R::Busy); f.transfer();
	CHECK(f.tx.readyToCommit() && f.runtime.current==before && !f.runtime.calls);
	CHECK(f.commit()==R::Ok && f.runtime.current==f.candidate && f.runtime.calls==1 && !f.tx.active());
	CHECK(f.commit()==R::Inactive && f.runtime.calls==1);
}
void testRejectedBegin(){
	Fixture f; auto& t=f.tx; auto& s=f.scratch;
	CHECK(t.begin(8,t.imageSize(),1,10,true,true,s)==R::Invalid);
	CHECK(t.begin(7,t.imageSize()-1,1,10,true,true,s)==R::Invalid);
	CHECK(t.begin(7,t.imageSize(),0,10,true,true,s)==R::Denied);
	CHECK(t.begin(7,t.imageSize(),1,10,false,true,s)==R::Denied);
	CHECK(t.begin(7,t.imageSize(),1,10,true,false,s)==R::Busy);
	f.runtime.captureAllowed=false; CHECK(f.begin()==R::Invalid && !t.active());
	f.runtime.captureAllowed=true; f.runtime.current[0]=0; CHECK(f.begin()==R::Invalid && !t.active());
	CHECK(!f.runtime.calls);
}
void testInvalidTransfer(){
	for(unsigned kind=0;kind<6;++kind){
		Fixture f; auto& t=f.tx; const auto before=f.runtime.current;
		CHECK(f.begin()==R::Ok);
		if(kind==0){ CHECK(t.append(8,f.candidate.data(),8,1,10,true,true)==R::Invalid); }
		if(kind==1){ CHECK(t.append(0,nullptr,8,1,10,true,true)==R::Invalid); }
		if(kind==2){ CHECK(t.append(0,f.candidate.data(),0,1,10,true,true)==R::Invalid); }
		if(kind==3){ CHECK(t.append(0,f.candidate.data(),f.candidate.size()+1,1,10,true,true)==R::Invalid); }
		if(kind==4){ CHECK(t.append(0,f.candidate.data(),8,1,10,true,true)==R::Ok && f.commit()==R::Invalid); }
		if(kind==5){ f.candidate.back()=1; f.transfer(); CHECK(!t.readyToCommit() && f.commit()==R::Invalid); }
		CHECK(!t.active() && f.runtime.current==before && !f.runtime.calls);
	}
}
void testInvalidation(){
	for(unsigned kind=0;kind<6;++kind){
		Fixture f; auto& t=f.tx; const auto before=f.runtime.current;
		CHECK(f.begin()==R::Ok); f.transfer(); CHECK(t.readyToCommit());
		if(kind==0){ CHECK(t.tick(2,11,true,true)==R::Denied); }
		if(kind==1){ CHECK(t.tick(1,11,false,true)==R::Denied); }
		if(kind==2){ CHECK(t.tick(1,11,true,false)==R::Busy); }
		if(kind==3){ CHECK(t.tick(1,110,true,true)==R::Expired); }
		if(kind==4){ t.abort(); }
		if(kind==5){ CHECK(t.commit(0,11,true,true)==R::Denied); }
		CHECK(f.commit()==R::Inactive && f.runtime.current==before && !f.runtime.calls);
	}
	Fixture f; CHECK(f.begin(0xfffffff0u)==R::Ok); f.transfer(0xfffffff0u); CHECK(f.commit(10)==R::Ok);
}
void testConflict(){
	for(auto offset:{std::size_t(32),std::size_t(950)}){
		Fixture f; CHECK(f.begin()==R::Ok); f.transfer(); CHECK(f.tx.readyToCommit());
		f.runtime.current[offset]=6; const auto changed=f.runtime.current;
		CHECK(!f.tx.readyToCommit() && f.commit()==R::Conflict && f.runtime.current==changed && !f.runtime.calls);
	}
	Fixture f; const auto before=f.runtime.current; CHECK(f.begin()==R::Ok); f.transfer(); f.runtime.applyAllowed=false;
	CHECK(f.commit()==R::Busy && !f.tx.active() && f.runtime.current==before && f.runtime.calls==1);
}
int main(){ testApply(); testRejectedBegin(); testInvalidTransfer(); testInvalidation(); testConflict(); std::cout<<"history configuration transaction PASS\n"; }

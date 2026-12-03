#include <dance_transaction.hpp>
#include <dance_table.hpp>
#include <cstdlib>
#include <iostream>
using namespace keycore;
#define CHECK(x) do { if(!(x)){ std::cerr<<__LINE__<<": "<<#x<<'\n'; std::exit(1); } }while(false)
void testTransaction(){
	using R=TransactionResult;
	Action actions[4]{}; DynamicKeymap map(actions,2,2); DanceTable<2> table; DanceTransaction<2> tx(map,7,100);
	DanceEntry entry{1,0,{{key(4),key(5),{}},key(6),2}};
	std::array<std::uint8_t,48> image{}; CHECK(saveDanceImage(map,7,&entry,1,image.data(),image.size()));
	auto apply=[&](const std::uint8_t* data,std::size_t size){ return table.apply(map,7,data,size,true,true); };
	auto begin=[&](std::uint32_t now){ return tx.begin(7,image.size(),3,now,true,true); };
	CHECK(tx.begin(7,image.size(),3,0,false,true)==R::Denied); CHECK(tx.begin(7,image.size(),3,0,true,false)==R::Busy);
	CHECK(tx.begin(8,image.size(),3,0,true,true)==R::Invalid); CHECK(tx.begin(7,49,3,0,true,true)==R::Invalid); CHECK(tx.begin(7,112,3,0,true,true)==R::Invalid);
	CHECK(begin(0)==R::Ok && begin(1)==R::Busy); CHECK(tx.append(8,image.data(),8,3,2,true,true)==R::Invalid && !tx.active());
	CHECK(begin(3)==R::Ok); CHECK(tx.append(0,image.data(),8,3,4,true,true)==R::Ok); CHECK(tx.commit(3,5,true,true,apply)==R::Invalid && !tx.active() && table.count()==0);
	CHECK(begin(6)==R::Ok); CHECK(tx.tick(4,7,true,true)==R::Denied && !tx.active());
	CHECK(begin(8)==R::Ok); CHECK(tx.tick(3,9,false,true)==R::Denied && !tx.active());
	CHECK(begin(10)==R::Ok); CHECK(tx.tick(3,11,true,false)==R::Busy && !tx.active());
	CHECK(begin(0xfffffff0u)==R::Ok); CHECK(tx.tick(3,83,true,true)==R::Ok); CHECK(tx.tick(3,84,true,true)==R::Expired && !tx.active());
	CHECK(begin(100)==R::Ok); for(std::size_t i=0;i<image.size();i+=8){ CHECK(tx.append(i,image.data()+i,8,3,101,true,true)==R::Ok); }
	CHECK(tx.commit(3,102,true,true,apply)==R::Ok && table.count()==1 && !tx.active()); CHECK(tx.commit(3,103,true,true,apply)==R::Inactive);
	auto bad=image; bad[20]^=1; CHECK(begin(104)==R::Ok); CHECK(tx.append(0,bad.data(),bad.size(),3,105,true,true)==R::Ok); CHECK(tx.commit(3,106,true,true,apply)==R::Invalid && table.count()==1);
	CHECK(begin(107)==R::Ok); tx.abort(); CHECK(!tx.active() && tx.imageSize()==0);
}
int main(){ testTransaction(); std::cout<<"dance transaction tests PASS\n"; }

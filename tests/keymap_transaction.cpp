#include <keymap_transaction.hpp>
#include <cstdlib>
#include <iostream>
#include <limits>
using namespace keycore;
#define CHECK(x) do { if(!(x)){ std::cerr<<__LINE__<<": "<<#x<<'\n'; std::exit(1); } }while(false)
using Result=TransactionResult;
void testTransaction(){
	constexpr std::uint32_t board=0x53533434,session=7;
	Action live[220]{}, target[220]{}; DynamicKeymap map(live,44,5), other(target,44,5);
	CHECK(map.set(0,0,key(4))); CHECK(other.set(0,0,key(5))); CHECK(other.set(4,43,key(6,2)));
	KeymapTransaction<220> tx(map,board,100);
	std::array<std::uint8_t,tx.imageSize()> image{}; CHECK(saveKeymap(other,board,image.data(),image.size()));
	auto begin=[&](std::uint32_t now){ return tx.begin(board,image.size(),session,now,true,true); };
	auto append=[&](std::size_t offset,std::size_t size,std::uint32_t now){ return tx.append(offset,image.data()+offset,size,session,now,true,true); };
	auto unchanged=[&](){ CHECK(live[0].usage==4 && live[219].usage==0); };
	CHECK(tx.begin(7,image.size(),session,0,true,true)==Result::Invalid);
	CHECK(tx.begin(board,image.size(),session,0,false,true)==Result::Denied);
	CHECK(tx.begin(board,image.size(),session,0,true,false)==Result::Busy);
	CHECK(begin(0)==Result::Ok); CHECK(begin(1)==Result::Busy); CHECK(append(0,4,1)==Result::Ok); CHECK(tx.commit(session,2,true,true)==Result::Invalid); unchanged();
	CHECK(begin(10)==Result::Ok); CHECK(append(0,4,11)==Result::Ok); CHECK(append(0,4,12)==Result::Invalid); unchanged();
	CHECK(begin(20)==Result::Ok); CHECK(tx.append(0,image.data(),std::numeric_limits<std::size_t>::max(),session,21,true,true)==Result::Invalid); unchanged();
	CHECK(begin(30)==Result::Ok); CHECK(append(0,image.size(),31)==Result::Ok); CHECK(tx.tick(session,32,false,true)==Result::Denied); CHECK(tx.commit(session,33,true,true)==Result::Inactive); unchanged();
	CHECK(begin(40)==Result::Ok); CHECK(append(0,image.size(),41)==Result::Ok); CHECK(tx.tick(session+1,42,true,true)==Result::Denied); unchanged();
	CHECK(begin(50)==Result::Ok); CHECK(append(0,image.size(),51)==Result::Ok); CHECK(tx.tick(session,52,true,false)==Result::Busy); unchanged();
	CHECK(begin(0xfffffff0u)==Result::Ok); CHECK(tx.tick(session,83,true,true)==Result::Ok); CHECK(tx.tick(session,84,true,true)==Result::Expired); unchanged();
	CHECK(begin(100)==Result::Ok); image[16]^=1; CHECK(append(0,image.size(),101)==Result::Ok); CHECK(tx.commit(session,102,true,true)==Result::Invalid); image[16]^=1; unchanged();
	CHECK(begin(110)==Result::Ok); CHECK(append(0,image.size(),111)==Result::Ok); CHECK(map.set(0,1,key(7))); CHECK(tx.commit(session,112,true,true)==Result::Conflict); unchanged(); CHECK(live[1].usage==7);
	CHECK(begin(120)==Result::Ok); for(std::size_t i=0;i<image.size();i+=7){ CHECK(append(i,std::min<std::size_t>(7,image.size()-i),121)==Result::Ok); } CHECK(tx.commit(session,122,true,true)==Result::Ok); CHECK(!tx.active()); CHECK(live[0].usage==5 && live[1].usage==0 && live[219].usage==6 && live[219].mods==2);
}
int main(){ testTransaction(); std::cout<<"keymap transaction tests PASS\n"; }

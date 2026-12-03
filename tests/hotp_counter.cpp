#include "../keycore/auth/oath/hotp_counter.hpp"
#include <cassert>
using keycore::consumeHotp;
struct Store {
	enum class Failure { None, Read, BeforeCommit, AfterCommit, Conflict };
	std::uint64_t counter=0;
	Failure failure=Failure::None;
	bool read(std::uint64_t id,std::uint64_t& out){
		if(id!=1 || failure==Failure::Read){ return false; }
		out=counter; return true;
	}
	bool advance(std::uint64_t id,std::uint64_t expected,std::uint64_t next){
		if(failure==Failure::Conflict){ ++counter; }
		if(id!=1 || expected!=counter || next!=expected+1 || failure==Failure::BeforeCommit){ return false; }
		counter=next; return failure!=Failure::AfterCommit;
	}
};
int main(){
	Store store;
	unsigned calls=0;
	bool calculateOk=true;
	auto calculate=[&](std::uint64_t id,std::uint64_t counter,std::uint32_t& out){
		assert(id==1);
		++calls; out=static_cast<std::uint32_t>(counter); return calculateOk;
	};
	std::uint32_t code=999;
	assert(!consumeHotp(store,calculate,0,code) && calls==0 && code==999);
	assert(!consumeHotp(store,calculate,2,code) && calls==0 && code==999);
	store.failure=Store::Failure::Read;
	assert(!consumeHotp(store,calculate,1,code) && calls==0 && store.counter==0 && code==999);
	store.failure=Store::Failure::None;
	calculateOk=false;
	assert(!consumeHotp(store,calculate,1,code) && store.counter==0 && code==999);
	calculateOk=true;
	store.failure=Store::Failure::BeforeCommit;
	assert(!consumeHotp(store,calculate,1,code) && store.counter==0 && code==999);
	store.failure=Store::Failure::AfterCommit;
	assert(!consumeHotp(store,calculate,1,code) && store.counter==1 && code==999);
	store.failure=Store::Failure::None;
	assert(consumeHotp(store,calculate,1,code) && store.counter==2 && code==1);
	// 応答が失われても再試行では次のカウンターを使用する。
	assert(consumeHotp(store,calculate,1,code) && store.counter==3 && code==2);
	store.failure=Store::Failure::Conflict;
	assert(!consumeHotp(store,calculate,1,code) && store.counter==4 && code==2);
	store.failure=Store::Failure::None;
	assert(consumeHotp(store,calculate,1,code) && store.counter==5 && code==4);
	store.counter=std::numeric_limits<std::uint64_t>::max();
	const auto before=calls;
	assert(!consumeHotp(store,calculate,1,code) && calls==before && code==4);
}

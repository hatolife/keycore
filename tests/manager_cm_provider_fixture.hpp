#pragma once
#include <keycore/manager_cm_backend.hpp>
// 合成データだけのホスト試験用。ネイティブCM/製品Storeの代替にはしない。
namespace cm_test {
using namespace keycore;
struct Clock { std::uint32_t value=1; std::uint32_t operator()() const{ return value; } };
struct Provider {
	Clock& clock;
	ManagerWriteCoordinator& coordinator;
	std::uint64_t active=0,serial=0,revision=1;
	std::uint32_t count=2,attempts=0,deletes=0,delay=0;
	std::uint8_t ids[2][2]={{1,2},{3,4}},users[2]={'a','b'};
	ManagerPasskeyDisplay display[2]{};
	bool badRecord=false,doubleVisit=false;
	unsigned changedAfter=0;
	Provider(Clock& c,ManagerWriteCoordinator& coord):clock(c),coordinator(coord){ display[0].rp={9,"a.invalid"}; display[1].rp={9,"b.invalid"}; }
	void invalidate(){ active=0; }
	std::uint64_t grant() const{ return active; }
	bool authenticate(const std::uint8_t* pin,std::size_t size){
		CHECK(!coordinator.beginFido()); ++clock.value; ++attempts;
		if(size!=4 || std::memcmp(pin,"1234",4)!=0){ return false; }
		active=++serial; return true;
	}
	bool info(std::uint64_t grant,ManagerPasskeyInfo& out){
		CHECK(!coordinator.beginFido()); ++clock.value;
		if(!grant || grant!=active){ return false; } out={revision,count,8-count}; return true;
	}
	ManagerCmRecord row(std::uint32_t index){ return {display[index],ids[index],2,users+index,badRecord?65u:1u}; }
	template<class Visit> bool withRecord(std::uint64_t grant,std::uint32_t index,Visit visit){
		CHECK(!coordinator.beginFido()); ++clock.value;
		if(!grant || grant!=active || index>=count){ return false; }
		const bool ok=visit(row(index)); if(doubleVisit){ visit(row(index)); } return ok;
	}
	template<class Verify> bool erase(std::uint64_t grant,std::uint64_t expected,std::uint32_t index,Verify verify){
		CHECK(!coordinator.beginFido()); clock.value+=delay+1;
		if(!grant || grant!=active || revision!=expected || index>=count || !verify(row(index))){ return false; }
		for(auto i=index+1;i<count;++i){ std::memcpy(ids[i-1],ids[i],2); users[i-1]=users[i]; display[i-1]=display[i]; }
		--count; ++revision; ++deletes;
		if(count){
			if(changedAfter==1){ ++users[0]; }
			if(changedAfter==2){ display[0].name={3,"new"}; }
			if(changedAfter==3){ ids[0][1]^=1; }
			if(changedAfter==4){ badRecord=true; }
		}
		return true;
	}
};
}

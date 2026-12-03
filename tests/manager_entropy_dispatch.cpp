#include "manager_entropy_dispatch.hpp"
#include <array>
#include <cstdlib>
#include <iostream>
#include <string>
using namespace keycore;
#define CHECK(x) do { if(!(x)){ std::cerr<<__LINE__<<": "<<#x<<'\n'; std::exit(1); } }while(false)
using R=ManagerEntropyResult;
void testDispatch(){
	ManagerAccess access({true,true,true}); ManagerHttpSlot<1024> slot;
	const ManagerHttpPolicy policy{"keycore.local","http://keycore.local","0123456789abcdef0123456789abcdef",64};
	const std::string head="POST /api/v1/entropy-supplement HTTP/1.1\r\nHost: keycore.local\r\nOrigin: http://keycore.local\r\nContent-Type: application/octet-stream\r\nX-KeyCore-CSRF: 0123456789abcdef0123456789abcdef\r\nContent-Length: ";
	unsigned now=0;
	auto prepare=[&](unsigned size=64){ const auto message=head+std::to_string(size)+"\r\n\r\n"+std::string(size,'\x35'); CHECK(slot.begin(7,access.generation(),++now,policy)); CHECK(slot.append(7,access.generation(),++now,message.data(),message.size())==ManagerHttpResult::Ok); };
	auto evidence=[&](ManagerTransport transport=ManagerTransport::Http){ return ManagerEvidence{transport,false,false,false,false,access.generation()}; };
	auto run=[&](ManagerTransport transport=ManagerTransport::Http){ return dispatchManagerEntropy(slot,access,evidence(transport),true,7,++now); };
	prepare(); CHECK(run()==R::Denied); CHECK(keycore_rng_available()!=0);
	CHECK(access.select(ManagerMode::Basic,true));
	prepare(); CHECK(run()==R::Unavailable); CHECK(keycore_rng_available()!=0);
	CHECK(keycore_rng_initialize()==0);
	prepare(63); CHECK(run()==R::Invalid);
	prepare(); auto stale=evidence(); --stale.generation;
	CHECK(dispatchManagerEntropy(slot,access,stale,true,7,++now)==R::Denied);
	CHECK(dispatchManagerEntropy(slot,access,evidence(),true,8,++now)==R::Denied);
	CHECK(dispatchManagerEntropy(slot,access,evidence(),false,7,++now)==R::Denied);
	CHECK(run()==R::Ok); CHECK(run()==R::Denied);
	prepare(); CHECK(run()==R::Unavailable);
	CHECK(access.select(ManagerMode::Secure,true));
	prepare(); CHECK(run()==R::Denied);
	prepare(); CHECK(run(ManagerTransport::VerifiedHttps)==R::Unavailable);
	std::array<std::uint8_t,32> out{}; CHECK(keycore_rng_fill(out.data(),out.size())==0);
}
int main(){ testDispatch(); std::cout<<"Manager entropy real DRBG dispatch PASS\n"; }

#include <keycore/manager_access.hpp>
#include <cstdlib>
#include <iostream>
using namespace keycore;
#define CHECK(x) do { if(!(x)){ std::cerr<<__LINE__<<": "<<#x<<'\n'; std::exit(1); } }while(false)
using T=ManagerTransport; using M=ManagerMode; using O=ManagerOperation;
void testRoute(){
	for(unsigned route=0;route<6;++route){
		ManagerAccess a({true,true,true,static_cast<T>(route)});
		CHECK(!a.select(M::Basic,false)); CHECK(a.select(M::Basic,true)==(route<2));
		for(unsigned t=0;t<6;++t){ for(unsigned op=0;op<256;++op){ for(unsigned bits=0;bits<16;++bits){
			const auto operation=static_cast<O>(op); const auto transport=static_cast<T>(t);
			const ManagerEvidence e{transport,bool(bits&1),bool(bits&2),bool(bits&4),bool(bits&8),a.generation()};
			const bool publicOp=operation==O::PublicInfo || operation==O::ReadKeymap;
			const bool writeOp=operation==O::ApplyKeymap || operation==O::SaveKeymap;
			const bool expected=route<2 && t==route && (publicOp || (route==0 && operation==O::SupplementEntropy) || (writeOp && (bits&4)));
			CHECK(a.admit(operation,e)==expected);
		} } }
		const auto stale=a.generation(); CHECK(a.select(M::Secure,true));
		CHECK(!a.admit(O::ReadKeymap,{static_cast<T>(route),true,true,true,true,stale}));
		CHECK(!a.admit(O::ReadKeymap,{T::ConfigHid,true,true,true,true,a.generation()}));
		CHECK(a.admit(O::ReadKeymap,{T::VerifiedHttps,false,false,false,false,a.generation()}));
		a.connectionChanged(); CHECK(!a.admit(O::ReadKeymap,{T::VerifiedHttps,true,true,true,true,a.generation()}));
	}
	ManagerAccess defaultAccess({true,false,false}); CHECK(defaultAccess.select(M::Basic,true));
	CHECK(defaultAccess.admit(O::ReadKeymap,{T::Http,false,false,false,false,defaultAccess.generation()}));
	CHECK(!defaultAccess.admit(O::ReadKeymap,{T::ConfigHid,true,true,true,true,defaultAccess.generation()}));
}
int main(){ testRoute(); std::cout<<"manager Basic route tests PASS\n"; }

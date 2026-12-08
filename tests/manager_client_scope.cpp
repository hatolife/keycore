#include "manager_client_scope.hpp"
#include <cstdlib>
#include <iostream>
using namespace keycore;
#define CHECK(x) do { if(!(x)){ std::cerr<<__LINE__<<": "<<#x<<'\n'; std::exit(1); } }while(false)
void testScope(){
	using R=ManagerClientResource;
	const ManagerClientScope grant{1,2,3,R::OtpCode};
	const ManagerClientRequest request{grant,4,5};
	CHECK(managerClientScopeAllows(grant,request,4,5));
	for(unsigned i=0;i<256;++i){
		auto candidate=request; candidate.scope.resource=static_cast<R>(i);
		CHECK(managerClientScopeAllows(grant,candidate,4,5)==(i==1));
	}
	for(unsigned i=0;i<6;++i){
		auto candidate=request;
		if(i==0){ ++candidate.scope.client; }
		if(i==1){ ++candidate.scope.record; }
		if(i==2){ ++candidate.scope.registration; }
		if(i==3){ ++candidate.channel; }
		if(i==4){ ++candidate.access; }
		if(i==5){ candidate.scope.resource=R::Password; }
		CHECK(!managerClientScopeAllows(grant,candidate,4,5));
	}
	CHECK(!managerClientScopeAllows({},request,4,5));
	CHECK(!managerClientScopeAllows(grant,{},4,5));
	CHECK(!managerClientScopeAllows(grant,request,0,5));
	CHECK(!managerClientScopeAllows(grant,request,4,0));
	CHECK(!managerClientScopeAllows(grant,request,4,6));
	CHECK(!managerClientScopeAllows({1,2,4,R::OtpCode},request,4,5));
	const ManagerClientScope password{1,2,3,R::Password};
	CHECK(managerClientScopeAllows(password,{password,4,5},4,5));
}
int main(){ testScope(); std::cout<<"manager client scope tests PASS\n"; }

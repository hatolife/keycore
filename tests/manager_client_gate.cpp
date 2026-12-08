#include "manager_client_gate.hpp"
#include <cstdlib>
#include <iostream>
using namespace keycore;
#define CHECK(x) do { if(!(x)){ std::cerr<<__LINE__<<": "<<#x<<'\n'; std::exit(1); } }while(false)
using R=ManagerClientRegistry<2>; using M=ManagerMode; using T=ManagerTransport; using O=ManagerOperation; using K=ManagerClientResource;
void testGate(){
	ManagerAccess access({true,true,true}); ManagerClientGate<2> gate(access); ManagerClientFingerprint a{}; a[0]=1;
	auto image=R::initial(); R::Image next{}; CHECK(R::add(image,a,K::OtpCode,7,next)); image=next;
	bool linked=true; std::uint64_t leaseId=4;
	auto live=[&](const ManagerClientPeer& p){ return linked && p.fingerprint==a; };
	auto load=[&](R::Image& out){ out=image; return true; };
	auto lease=[&](const ManagerClientPeer&,K k,std::uint64_t id){ if(k==K::OtpCode && id==7){ return leaseId; } return std::uint64_t(0); };
	ManagerClientPeer p{a,1,access.generation(),T::PairedEncrypted};
	CHECK(!gate.begin(p,0,live,load)); CHECK(access.select(M::Paired,true)); p.generation=access.generation(); p.transport=T::VerifiedHttps;
	CHECK(!gate.begin(p,0,live,load)); p.transport=T::PairedEncrypted; CHECK(gate.begin(p,0,live,load));
	for(unsigned i=0;i<256;++i){ if(static_cast<O>(i)!=O::ReadOtpCode){ CHECK(!gate.admit(1,i+1,static_cast<O>(i),7,1,live,load,lease)); } }
	CHECK(!gate.admit(1,300,O::ReadOtpCode,8,2,live,load,lease)); leaseId=0; CHECK(!gate.admit(1,301,O::ReadOtpCode,7,3,live,load,lease));
	leaseId=4; CHECK(gate.admit(1,302,O::ReadOtpCode,7,4,live,load,lease)); CHECK(gate.permit(1,302,4,live,load,lease));
	CHECK(!gate.permit(1,303,4,live,load,lease)); CHECK(!gate.finish(2,302)); CHECK(gate.finish(1,302)); CHECK(!gate.permit(1,302,4,live,load,lease));
	CHECK(gate.admit(1,303,O::ReadOtpCode,7,5,live,load,lease)); leaseId=5; CHECK(!gate.permit(1,303,5,live,load,lease)); CHECK(!gate.finish(1,303));
	p.channel=2; CHECK(gate.begin(p,10,live,load)); CHECK(gate.admit(2,1,O::ReadOtpCode,7,11,live,load,lease)); linked=false; CHECK(!gate.permit(2,1,12,live,load,lease));
	linked=true; p.channel=3; CHECK(gate.begin(p,20,live,load)); CHECK(gate.admit(3,1,O::ReadOtpCode,7,21,live,load,lease)); access.stop(); CHECK(!gate.permit(3,1,22,live,load,lease));
	CHECK(access.select(M::Paired,true)); p.generation=access.generation(); p.channel=4; CHECK(gate.begin(p,100,live,load)); CHECK(!gate.admit(4,1,O::ReadOtpCode,7,300100,live,load,lease));
	p.channel=5; CHECK(gate.begin(p,1000,live,load)); CHECK(!gate.admit(5,1,O::ReadOtpCode,7,999,live,load,lease));
}
int main(){ testGate(); std::cout<<"manager client gate PASS\n"; }

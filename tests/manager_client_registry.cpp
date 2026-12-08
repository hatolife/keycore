#include "manager_client_registry.hpp"
#include <cstdlib>
#include <iostream>
using namespace keycore;
#define CHECK(x) do { if(!(x)){ std::cerr<<__LINE__<<": "<<#x<<'\n'; std::exit(1); } }while(false)
using R=ManagerClientRegistry<2>; using Kind=ManagerClientResource;
void testRegistry(){
	ManagerClientFingerprint a{},b{},c{}; a[0]=1; b[0]=2; c[0]=3;
	auto image=R::initial(); R::Image next{}; ManagerClientScope scope;
	CHECK(R::valid(image) && !R::find(image,a,scope));
	CHECK(!R::add(image,{},Kind::OtpCode,9,next));
	CHECK(!R::add(image,a,Kind::OtpCode,0,next));
	CHECK(R::add(image,a,Kind::OtpCode,9,next)); image=next;
	CHECK(R::find(image,a,scope) && scope.client==1 && scope.registration==1 && scope.record==9);
	CHECK(!R::add(image,a,Kind::Password,10,next));
	CHECK(R::add(image,b,Kind::Password,10,next)); image=next;
	CHECK(!R::add(image,c,Kind::OtpCode,12,next));
	CHECK(R::revoke(image,1,next)); image=next;
	CHECK(!R::find(image,a,scope) && !R::revoke(image,1,next));
	CHECK(R::add(image,a,Kind::OtpCode,9,next)); image=next;
	CHECK(R::find(image,a,scope) && scope.client==3 && scope.registration==3);
	auto bad=image; bad[0]=0; CHECK(!R::valid(bad)); bad=image; bad[8+13]=1; CHECK(!R::valid(bad));
	bad=image; bad[4]=0; CHECK(!R::valid(bad));
	bad=R::initial(); for(unsigned i=4;i<8;++i){ bad[i]=255; } CHECK(R::valid(bad) && !R::add(bad,a,Kind::OtpCode,9,next));
}
void testSession(){
	ManagerClientFingerprint a{},b{}; a[0]=1; b[0]=2;
	auto image=R::initial(); R::Image next{}; bool healthy=true;
	CHECK(R::add(image,a,Kind::OtpCode,9,next)); image=next;
	auto load=[&](R::Image& out){ if(!healthy){ return false; } out=image; return true; };
	ManagerClientSession<2> session;
	CHECK(!session.begin(b,1,1,load)); CHECK(!session.begin(a,1,1,load)); CHECK(session.begin(a,2,1,load));
	CHECK(!session.begin(a,3,1,load)); CHECK(!session.admit(2,1,0,Kind::OtpCode,9,load));
	CHECK(!session.admit(2,1,1,Kind::OtpCode,10,load)); CHECK(!session.admit(2,1,1,Kind::OtpCode,9,load));
	CHECK(!session.admit(2,1,2,Kind::Password,9,load)); CHECK(session.admit(2,1,3,Kind::OtpCode,9,load));
	CHECK(!session.admit(2,1,3,Kind::OtpCode,9,load)); CHECK(!session.admit(2,1,4,Kind::OtpCode,9,load)); CHECK(session.permit(2,1,3,load)); CHECK(!session.permit(2,1,4,load)); CHECK(session.finish(3)); CHECK(!session.finish(3)); CHECK(!session.permit(2,1,3,load)); CHECK(session.admit(2,1,4,Kind::OtpCode,9,load));
	CHECK(R::revoke(image,1,next)); image=next; CHECK(!session.permit(2,1,4,load)); CHECK(!session.finish(4));
	CHECK(R::add(image,a,Kind::OtpCode,9,next)); image=next; CHECK(!session.admit(2,1,4,Kind::OtpCode,9,load));
	CHECK(session.begin(a,3,1,load)); CHECK(!session.live(3,2,load)); CHECK(!session.live(3,1,load));
	CHECK(session.begin(a,4,2,load)); healthy=false; CHECK(!session.live(4,2,load)); healthy=true; CHECK(!session.live(4,2,load));
	CHECK(session.begin(a,5,2,load)); session.close(); CHECK(!session.begin(a,5,2,load));
}
int main(){ testRegistry(); testSession(); std::cout<<"manager client registry PASS\n"; }

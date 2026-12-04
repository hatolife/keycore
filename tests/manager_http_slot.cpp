#include <keycore/manager_http_slot.hpp>
#include <cstdlib>
#include <iostream>
#include <string>
using namespace keycore;
#define CHECK(x) do { if(!(x)){ std::cerr<<__LINE__<<": "<<#x<<'\n'; std::exit(1); } }while(false)
using R=ManagerHttpResult;
void testSlot(){
	const ManagerHttpPolicy p{"keycore.local","http://keycore.local","0123456789abcdef0123456789abcdef",1024};
	const std::string s="POST /api/v1/apply HTTP/1.1\r\nHost: keycore.local\r\nOrigin: http://keycore.local\r\nContent-Length: 3\r\nContent-Type: application/octet-stream\r\nX-KeyCore-CSRF: 0123456789abcdef0123456789abcdef\r\n\r\nabc";
	ManagerHttpSlot<> slot; ManagerHttpRequest out;
	CHECK(slot.begin(1,2,100,p) && !slot.begin(2,2,100,p));
	CHECK(slot.append(2,2,100,s.data(),s.size())==R::Forbidden);
	for(std::size_t i=0;i<s.size();++i){ const auto result=slot.append(1,2,100,s.data()+i,1); if(i+1==s.size()){ CHECK(result==R::Ok); }else{ CHECK(result==R::Incomplete); CHECK(!slot.take(1,2,100,out)); } }
	CHECK(!slot.take(2,2,100,out)); CHECK(slot.take(1,2,100,out) && out.body.equals("abc")); const char* body=out.body.data;
	CHECK(!slot.take(1,2,100,out) && !slot.finish(2) && !slot.release(2,2) && !slot.release(1,3)); CHECK(body[0]=='a' && slot.release(1,2)); CHECK(body[0]==0 && body[1]==0 && body[2]==0); CHECK(slot.poll(2,100) && !slot.release(1,2) && !slot.take(1,2,100,out) && slot.finish(1));
	for(std::size_t split=1;split<s.size();++split){ CHECK(slot.begin(1,2,100,p)); CHECK(slot.append(1,2,100,s.data(),split)==R::Incomplete); CHECK(slot.append(1,2,100,s.data()+split,s.size()-split)==R::Ok); CHECK(slot.take(1,2,100,out) && slot.finish(1)); }
	CHECK(slot.begin(1,2,100,p)); CHECK(slot.append(1,2,100,s.data(),1)==R::Incomplete); CHECK(slot.append(1,2,5100,s.data()+1,s.size()-1)==R::Forbidden);
	CHECK(slot.begin(1,2,100,p)); CHECK(slot.append(1,2,99,s.data(),1)==R::Forbidden);
	CHECK(slot.begin(1,2,100,p)); CHECK(!slot.poll(3,100)); CHECK(slot.begin(1,3,100,p)); CHECK(slot.finish(1));
	CHECK(slot.begin(1,2,0xfffffff0u,p)); CHECK(slot.append(1,2,16,s.data(),s.size())==R::Ok); CHECK(slot.take(1,2,16,out) && slot.finish(1));
	CHECK(slot.begin(1,2,100,p)); std::string excess(6000,'x'); CHECK(slot.append(1,2,100,excess.data(),excess.size())==R::TooLarge);
	CHECK(slot.begin(1,2,100,p)); auto twice=s+s; CHECK(slot.append(1,2,100,twice.data(),twice.size())==R::Invalid);
	CHECK(slot.begin(1,2,100,p)); CHECK(slot.append(1,2,100,s.data(),s.size())==R::Ok); CHECK(slot.append(1,2,100,s.data(),1)==R::Invalid); CHECK(!slot.take(1,2,100,out) && !slot.finish(1));
	CHECK(slot.begin(1,2,100,p)); CHECK(slot.append(1,3,100,s.data(),1)==R::Forbidden); CHECK(slot.begin(1,3,100,p) && slot.finish(1));
	ManagerHttpSlot<1024> small; CHECK(small.begin(1,2,100,p)); std::string limit(1024,'a'); CHECK(small.append(1,2,100,limit.data(),limit.size())==R::TooLarge);
}
int main(){ testSlot(); std::cout<<"manager HTTP slot tests PASS\n"; }

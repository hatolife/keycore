#include "manager_tls_link.hpp"
#include <cstdlib>
#include <iostream>
using namespace keycore;
#define CHECK(x) do { if(!(x)){ std::cerr<<__LINE__<<": "<<#x<<'\n'; std::exit(1); } }while(false)
enum class R { Pending, Ready, Closed, Failed };
struct Tls {
	R result=R::Pending; bool open=false,started=false,reportOpen=true; unsigned closes=0,steps=0;
	bool start(){ started=true; return true; }
	void close(){ open=started=false; ++closes; }
	bool established() const{ return open; }
	R handshake(){ CHECK(started); ++steps; if(result==R::Ready && reportOpen){ open=true; } return result; }
};
using Link=ManagerTlsLink<Tls,10>;
const ManagerTlsLinkEpoch epoch{1,2,3};
void testEpochs(){
	Tls tls; Link link(tls); const auto start=[](Tls& t){ return t.start(); };
	for(auto e:{ManagerTlsLinkEpoch{0,2,3},ManagerTlsLinkEpoch{1,0,3},ManagerTlsLinkEpoch{1,2,0}}){ CHECK(!link.begin(e,0,start) && !tls.started); }
	CHECK(link.begin(epoch,1,start) && !link.begin(epoch,1,start));
	CHECK(!link.authorized(epoch,1) && link.poll(epoch,2)==R::Pending);
	tls.result=R::Ready; CHECK(link.poll(epoch,3)==R::Ready && link.authorized(epoch,3));
	CHECK(link.poll(epoch,4)==R::Ready && tls.steps==2);
	for(auto e:{ManagerTlsLinkEpoch{2,2,3},ManagerTlsLinkEpoch{1,3,3},ManagerTlsLinkEpoch{1,2,4},ManagerTlsLinkEpoch{1,2,0}}){
		CHECK(!link.authorized(e,5) && !tls.started && !tls.open);
		CHECK(link.begin(epoch,6,start) && link.poll(epoch,7)==R::Ready);
	}
	link.stop(); CHECK(!link.authorized(epoch,8));
}
void testTimeoutAndFault(){
	Tls tls; Link link(tls); const auto start=[](Tls& t){ return t.start(); };
	CHECK(!link.begin(epoch,0,[](Tls& t){ t.start(); return false; }) && !tls.started);
	CHECK(link.begin(epoch,0,start) && link.poll(epoch,9)==R::Pending);
	CHECK(link.poll(epoch,10)==R::Failed && !tls.started && tls.steps==1);
	CHECK(link.begin(epoch,0xfffffffcu,start) && link.poll(epoch,2)==R::Pending);
	CHECK(link.poll(epoch,6)==R::Failed && !tls.started);
	CHECK(link.begin(epoch,100,start) && link.poll(epoch,99)==R::Failed && !tls.started);
	for(auto r:{R::Failed,R::Closed,R::Ready}){
		CHECK(link.begin(epoch,100,start)); tls.result=r; tls.reportOpen=false;
		CHECK(link.poll(epoch,101)==R::Failed && !tls.started && !link.authorized(epoch,101));
	}
	tls.reportOpen=true; CHECK(link.begin(epoch,100,start) && link.poll(epoch,101)==R::Ready);
	tls.open=false; CHECK(!link.authorized(epoch,102) && link.poll(epoch,102)==R::Failed && !tls.started);
}
int main(){ testEpochs(); testTimeoutAndFault(); std::cout<<"manager TLS link tests PASS\n"; }

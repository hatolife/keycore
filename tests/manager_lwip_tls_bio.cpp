#include "manager_lwip_tls_bio.hpp"
#include <cstdlib>
#include <iostream>
#include <string>
using namespace keycore;
#define CHECK(x) do { if(!(x)){ std::cerr<<__LINE__<<": "<<#x<<'\n'; std::exit(1); } }while(false)
namespace { unsigned received=0; bool stall=false,failWrite=false; std::string output; }
void tcp_recved(tcp_pcb*,u16_t size){ received+=size; }
u16_t tcp_sndbuf(tcp_pcb* pcb){ return pcb->sndbuf; }
err_t tcp_write(tcp_pcb* pcb,const void* data,u16_t size,unsigned flags){ CHECK(flags==TCP_WRITE_FLAG_COPY && size<=pcb->sndbuf); if(stall){ return ERR_MEM; } if(failWrite){ return ERR_VAL; } pcb->sndbuf-=size; output.append(static_cast<const char*>(data),size); return ERR_OK; }
using Bio=ManagerLwipTlsBio<-2,-3,-4,8>;
void receiveTest(){
	Bio bio; tcp_pcb pcb; unsigned char out[16]{}; char a[]="abc",b[]="def",c[]="ghij";
	pbuf tail{nullptr,b,3,3},head{&tail,a,6,3},next{nullptr,c,4,4};
	CHECK(!bio.attach(nullptr) && bio.attach(&pcb) && !bio.attach(&pcb));
	CHECK(Bio::recv(&bio,out,sizeof(out))==-2 && received==0);
	CHECK(bio.receive(&head)==ERR_OK && bio.buffered()==6 && received==0);
	CHECK(bio.receive(&next)==ERR_MEM && bio.buffered()==6 && received==0);
	CHECK(Bio::recv(&bio,out,4)==4 && !std::memcmp(out,"abcd",4) && received==4);
	CHECK(bio.receive(&next)==ERR_OK && bio.buffered()==6);
	CHECK(Bio::recv(&bio,out,sizeof(out))==6 && !std::memcmp(out,"efghij",6) && received==10);
	CHECK(Bio::recv(&bio,out,1)==-2);
	tail.tot_len=2; CHECK(bio.receive(&head)==ERR_VAL && !bio.live() && bio.buffered()==0);
	CHECK(Bio::recv(&bio,out,1)==-4); bio.detach(); CHECK(bio.attach(&pcb) && bio.buffered()==0);
	pbuf oversized{nullptr,a,9,9}; CHECK(bio.receive(&oversized)==ERR_VAL && !bio.live());
	bio.detach(); CHECK(bio.attach(&pcb)); CHECK(bio.receive(nullptr)==ERR_VAL && !bio.live());
}
void sendTest(){
	Bio bio; tcp_pcb pcb; pcb.sndbuf=3; const unsigned char data[]="abcdef";
	CHECK(bio.attach(&pcb) && bio.drained()); stall=true;
	CHECK(Bio::send(&bio,data,6)==-3 && bio.drained() && output.empty()); stall=false;
	CHECK(Bio::send(&bio,data,6)==3 && !bio.drained() && output=="abc");
	CHECK(Bio::send(&bio,data+3,3)==-3); CHECK(bio.acknowledge(2) && !bio.drained());
	pcb.sndbuf=3; CHECK(Bio::send(&bio,data+3,3)==3 && output=="abcdef");
	CHECK(bio.acknowledge(4) && bio.drained()); CHECK(!bio.acknowledge(1) && !bio.live());
	bio.detach(); CHECK(bio.attach(&pcb) && bio.drained()); pcb.sndbuf=3; failWrite=true;
	CHECK(Bio::send(&bio,data,3)==-4 && !bio.live() && !bio.drained()); failWrite=false;
	bio.detach(); CHECK(Bio::send(&bio,data,3)==-4 && !bio.attach(&pcb)); bio.detach(); CHECK(bio.attach(&pcb));
	CHECK(Bio::send(nullptr,data,3)==-4 && Bio::recv(nullptr,nullptr,1)==-4);
}
int main(){ receiveTest(); sendTest(); std::cout<<"manager lwIP TLS BIO tests PASS\n"; }

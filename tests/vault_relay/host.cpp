#include <cstdio>
#include <cstdlib>
#define KEYCORE_VAULT_RELAY_HOST 1
#define REQUIRE(x) do { if(!(x)){ std::fprintf(stderr,"%s line %u: %s\n",__FILE__,__LINE__,#x); std::exit(1); } }while(false)
#define TLS_CHECK(x) REQUIRE(!(x))
#include "device.hpp"
#include "limits.hpp"
namespace { unsigned failAt=0,allocations=0; }
extern "C" void* __real_calloc(std::size_t,std::size_t);
extern "C" void* __wrap_calloc(std::size_t count,std::size_t size){
	if(++allocations==failAt){ return nullptr; }
	return __real_calloc(count,size);
}

#define CHECK REQUIRE
namespace {
void emit(const char* text){ REQUIRE(std::fputs(text,stdout)>=0 && !std::fflush(stdout)); }
int receiveChar(){ return std::getchar(); }
}
#include "wire.hpp"

#ifdef KEYCORE_VAULT_RELAY_ANCHORS
#include "anchor_wire.hpp"
namespace {
Word transit(Word slot,bool sending,Word count,Byte* buffer){ return bridge(slot,sending,count,buffer); }
}
#endif

int main(){
	Material m;
	REQUIRE(std::fread(&m,1,sizeof m,stdin)==sizeof m);
	Device d(m);
	d.seed(m);
	limits(d);
	for(unsigned i=1;i<=8;++i){
		Session s(d,90+i);
		failAt=allocations+i;
		REQUIRE(!s.start() && allocations>=failAt && !s.monitor.held);
		failAt=0;
	}
	for(Word trial=d.first();trial<=Trials;++trial){
		Session s(d,trial);
		REQUIRE(s.start()==(trial!=NoTime));
		TlsFrame in{},out{};
		REQUIRE(transfer(trial,in,out,[&](){ return s.next(in,out); })==s.complete);
		s.verify();
	}
	emit("OK\n");
}

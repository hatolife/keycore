#include "boot_role.hpp"
#include <cstdlib>
#define CHECK(x) do { if(!(x)){ return EXIT_FAILURE; } }while(false)
int main(){
	ss44::BootRoleEvidence idle;
	for(unsigned i=0;i<2048;++i){ CHECK(!idle.sample(false,i)); }
	CHECK(!idle.sample(true,10)); CHECK(!idle.sample(false,10)); CHECK(!idle.sample(false,11)); CHECK(idle.sample(false,12));
	ss44::BootRoleEvidence interrupted;
	CHECK(!interrupted.sample(true,30)); CHECK(!interrupted.sample(false,31)); CHECK(!interrupted.sample(true,0)); CHECK(!interrupted.sample(false,1)); CHECK(interrupted.sample(false,2));
	ss44::BootRoleEvidence wrapped;
	CHECK(!wrapped.sample(true,2047)); CHECK(!wrapped.sample(false,0)); CHECK(wrapped.sample(false,1));
	return EXIT_SUCCESS;
}

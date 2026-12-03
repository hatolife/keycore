#include "../keycore/auth/oath/access.hpp"
#include <cassert>
#include <type_traits>
using namespace keycore;
static_assert(!std::is_copy_constructible<OathCodeCleanup>::value && !std::is_move_constructible<OathCodeCleanup>::value,"cleanup must not be copied or moved");
void testCleanup(){
	std::uint32_t code=123456;
	{ OathCodeCleanup cleanup(code); }
	assert(code==0);
	auto fail=[&](){ OathCodeCleanup cleanup(code); code=12345678; return false; };
	assert(!fail() && code==0);
	try{ OathCodeCleanup cleanup(code); code=12345678; throw 1; }catch(int){ assert(code==0); }
}
int main(){
	testCleanup();
	OathOutputGate gate;
	OathEvidence evidence;
	bool grant=true, active=true, calculated=true;
	unsigned count=0;
	std::uint32_t code=999;
	auto consume=[&](std::uint64_t id,OathOutput,OathEvidence& out){ assert(id); out=evidence; return grant; };
	auto live=[&](std::uint64_t,OathOutput){ return active; };
	auto calc=[&](std::uint64_t,std::uint32_t& out){ ++count; out=123456; return calculated; };
	auto get=[&](std::uint64_t id,OathOutput output,OathOutputPolicy policy,std::uint64_t now){ return gate.get(id,output,policy,now,consume,live,calc,code); };
	assert(!get(1,OathOutput::Display,{},0));
	evidence.unlocked=true;
	assert(!get(1,OathOutput::Copy,{},0));
	evidence.secureOwner=true;
	assert(!get(0,OathOutput::Display,{},0));
	assert(!get(1,OathOutput::Display,{true,false},0));
	assert(!get(1,OathOutput::Copy,{false,true},0));
	assert(!get(1,OathOutput::ManagerHid,{},0));
	assert(!get(1,OathOutput::PhysicalHid,{},0));
	evidence.pairedScope=true;
	assert(!get(1,OathOutput::Paired,{},0));
	assert(count==0 && code==999);
	assert(get(1,OathOutput::Display,{},0) && count==1 && code==123456);
	assert(!get(2,OathOutput::Copy,{},4999));
	assert(get(2,OathOutput::Copy,{},5000));
	evidence.secureOwner=false; evidence.physical=true;
	assert(!get(1,OathOutput::ManagerHid,{},10000));
	assert(get(1,OathOutput::PhysicalHid,{},10000));
	evidence.secureOwner=true; evidence.freshAuth=true;
	grant=false;
	assert(!get(1,OathOutput::ManagerHid,{true,true},15000));
	grant=true; active=false;
	assert(!get(1,OathOutput::ManagerHid,{true,true},15000));
	active=true; calculated=false;
	assert(!get(1,OathOutput::ManagerHid,{true,true},15000));
	calculated=true;
	assert(!get(1,OathOutput::ManagerHid,{true,true},19999));
	code=999;
	auto disconnect=[&](std::uint64_t,std::uint32_t& out){ active=false; out=123456; return true; };
	assert(!gate.get(1,OathOutput::ManagerHid,{},20000,consume,live,disconnect,code) && code==999);
	active=true;
	assert(!get(1,OathOutput::ManagerHid,{},19999));
	assert(!get(1,OathOutput::ManagerHid,{},30000));
}

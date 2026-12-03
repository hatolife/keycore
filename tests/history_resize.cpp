#include <history_resize.hpp>
#include <cstdlib>
#include <iostream>
using namespace keycore;
#define CHECK(x) do { if(!(x)){ std::cerr<<__LINE__<<": "<<#x<<'\n'; std::exit(1); } }while(false)
using K=HistoryEntryKind;
using S=HistoryResizeStatus;
void testResize(){
	const HistoryCapacityGeometry g{896,64,32,256,4096,16384};
	const HistoryResizeEntry entries[]={{1,K::Profile,true,false,false},{2,K::Profile,false,false,false},{3,K::Profile,false,true,false},{4,K::History,false,false,false},{5,K::History,false,true,false},{6,K::History,false,false,true}};
	auto plan=[&](HistoryLimits limits,const std::uint32_t* ids=nullptr,std::size_t n=0){ return planHistoryResize(g,{3,3},limits,entries,6,ids,n); };
	CHECK(plan({3,3}).status==S::Ready);
	CHECK(plan({100,3}).status==S::CapacityExceeded);
	CHECK(plan({0,3}).status==S::Protected && plan({3,1}).status==S::Protected);
	const auto p=plan({2,2}); CHECK(p.status==S::SelectionRequired && p.removeHistory==1 && p.removeProfiles==1 && p.current.requiredBytes==16384 && p.requested.requiredBytes==16384);
	const std::uint32_t both[]={4,2},partial[]={2},duplicate[]={2,2},active[]={1},protectedId[]={3},recovery[]={6},unknown[]={99};
	CHECK(plan({2,2},both,2).status==S::ConfirmationRequired);
	CHECK(plan({2,2},partial,1).status==S::SelectionRequired);
	CHECK(plan({2,2},duplicate,2).status==S::Invalid);
	CHECK(plan({2,2},active,1).status==S::Protected && plan({2,2},protectedId,1).status==S::Protected && plan({2,2},recovery,1).status==S::Protected);
	CHECK(plan({2,2},unknown,1).status==S::Invalid && plan({3,3},both,2).status==S::Invalid);
	CHECK(plan({3,0}).status==S::Invalid);
	CHECK(plan({2,2},nullptr,1).status==S::Invalid);
}
void testInvalid(){
	HistoryCapacityGeometry g{896,64,32,256,4096,8192};
	HistoryResizeEntry entries[]={{1,K::Profile,true,false,false},{2,K::History,false,false,false}};
	auto plan=[&](){ return planHistoryResize(g,{3,3},{1,1},entries,2); };
	const auto p=plan(); CHECK(p.status==S::Ready && p.current.status==HistoryCapacityStatus::Insufficient && p.requested.status==HistoryCapacityStatus::Fits && p.requested.requiredBytes==8192);
	entries[1].id=1; CHECK(plan().status==S::Invalid); entries[1].id=2;
	entries[0].active=false; CHECK(plan().status==S::Invalid); entries[0].active=true;
	entries[1].active=true; CHECK(plan().status==S::Invalid); entries[1].active=false;
	entries[1].kind=static_cast<K>(99); CHECK(plan().status==S::Invalid); entries[1].kind=K::History;
	CHECK(planHistoryResize(g,{0,1},{1,1},entries,2).status==S::Invalid);
	CHECK(planHistoryResize(g,{3,3},{1,1},nullptr,2).status==S::Invalid);
	g.pageBytes=0; CHECK(plan().status==S::Invalid);
}
int main(){ testResize(); testInvalid(); std::cout<<"history resize tests PASS\n"; }

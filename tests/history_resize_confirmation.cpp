#include <history_resize_confirmation.hpp>
#include <cstdlib>
#include <iostream>
using namespace keycore;
#define CHECK(x) do { if(!(x)){ std::cerr<<__LINE__<<": "<<#x<<'\n'; std::exit(1); } }while(false)
using K=HistoryEntryKind;
using S=HistoryResizeStatus;
struct Fixture {
	HistoryResizeConfirmation<4> confirmation;
	HistoryResizeContext context{1,2,3};
	HistoryCapacityGeometry geometry{896,64,32,256,4096,16384};
	HistoryLimits current{2,2},requested{1,1};
	HistoryResizeEntry entries[4]={{1,K::Profile,true,false,false},{2,K::Profile,false,false,false},{3,K::History,false,false,false},{4,K::History,false,false,false}};
	std::uint32_t selected[2]={2,3};
	HistoryResizeProposal prepare(){ return confirmation.prepare(context,geometry,current,requested,entries,4,selected,2); }
	bool confirm(std::uint64_t id){ return confirmation.confirm(id,context,geometry,current,requested,entries,4,selected,2); }
};
void testLifecycle(){
	Fixture f;
	const auto a=f.prepare(); CHECK(a.id && a.plan.status==S::ConfirmationRequired && f.confirmation.pending());
	CHECK(f.confirm(a.id) && !f.confirmation.pending() && !f.confirm(a.id));
	const auto b=f.prepare(); CHECK(b.id>a.id); f.confirmation.reset(); CHECK(!f.confirm(b.id));
	const auto c=f.prepare(),d=f.prepare(); CHECK(d.id>c.id && !f.confirm(c.id) && !f.confirm(d.id));
	const auto e=f.prepare(); CHECK(e.id>d.id && f.confirm(e.id));
	const auto ready=f.confirmation.prepare(f.context,f.geometry,f.current,f.current,f.entries,4);
	CHECK(ready.id && ready.plan.status==S::Ready && f.confirmation.confirm(ready.id,f.context,f.geometry,f.current,f.current,f.entries,4));
}
void testMismatch(){
	for(unsigned i=0;i<11;++i){
		Fixture f; const auto p=f.prepare(); CHECK(p.id);
		switch(i){
		case 0:{ ++f.context.device; break; }
		case 1:{ ++f.context.session; break; }
		case 2:{ ++f.context.revision; break; }
		case 3:{ f.geometry.reservedBytes+=4096; break; }
		case 4:{ ++f.current.history; break; }
		case 5:{ ++f.requested.history; break; }
		case 6:{ f.selected[1]=4; break; }
		case 7:{ f.entries[2].protectedEntry=true; break; }
		case 8:{ f.entries[3].id=5; break; }
		case 9:{ f.entries[3].recoveryRequired=true; break; }
		case 10:{ const auto a=f.entries[2]; f.entries[2]=f.entries[3]; f.entries[3]=a; break; }
		}
		CHECK(!f.confirm(p.id) && !f.confirmation.pending());
	}
}
void testInvalid(){
	Fixture f;
	const auto a=f.prepare(); CHECK(a.id);
	const auto b=f.confirmation.prepare(f.context,f.geometry,f.current,f.requested,f.entries,4,f.selected,1); CHECK(!b.id && b.plan.status==S::SelectionRequired && !f.confirm(a.id));
	const auto c=f.confirmation.prepare(f.context,f.geometry,f.current,f.requested,f.entries,5,f.selected,2); CHECK(!c.id && c.plan.status==S::Invalid);
	const auto d=f.confirmation.prepare(f.context,f.geometry,f.current,f.requested,f.entries,4,nullptr,2); CHECK(!d.id && d.plan.status==S::Invalid);
	f.context.revision=0; CHECK(!f.prepare().id);
	f.context.revision=3; const auto e=f.prepare(); CHECK(e.id && !f.confirmation.confirm(e.id,f.context,f.geometry,f.current,f.requested,nullptr,4,f.selected,2));
}
int main(){ testLifecycle(); testMismatch(); testInvalid(); std::cout<<"history resize confirmation tests PASS\n"; }

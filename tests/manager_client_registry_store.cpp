#include "manager_client_registry_store.hpp"
#include <cstdlib>
#include <iostream>
using namespace keycore;
#define CHECK(x) do { if(!(x)){ std::cerr<<__LINE__<<": "<<#x<<'\n'; std::exit(1); } }while(false)
using R=ManagerClientRegistry<2>; using W=OwnerLogWrite; using S=OwnerLogState;
struct Log {
	using Payload=R::Image;
	Payload image=R::initial(); S state=S::Ready; W result=W::Saved; unsigned writes=0;
	S load(Payload& out){ if(state==S::Ready){ out=image; } return state; }
	template<class Guard> W append(const Payload* expected,const Payload& next,Guard guard){
		++writes; if(!expected || *expected!=image){ return W::Conflict; }
		if(!guard()){ return W::Denied; }
		if(result==W::Saved || result==W::Uncertain){ image=next; } return result;
	}
};
void testStore(){
	Log log; ManagerClientRegistryStore<2,Log> store(log); ManagerClientFingerprint a{}; a[0]=1;
	const auto yes=[](){ return true; }; const auto no=[](){ return false; };
	CHECK(store.add(a,ManagerClientResource::OtpCode,5,no)==W::Denied && !log.writes);
	unsigned guards=0; CHECK(store.add(a,ManagerClientResource::OtpCode,5,[&](){ return ++guards<3; })==W::Denied && log.writes==1);
	CHECK(store.add(a,ManagerClientResource::OtpCode,5,yes)==W::Saved && log.writes==2);
	ManagerClientSession<2> session; auto load=[&](R::Image& out){ return store.load(out); };
	CHECK(session.begin(a,1,1,load)); CHECK(session.admit(1,1,1,ManagerClientResource::OtpCode,5,load));
	log.result=W::Conflict; CHECK(store.revoke(1,yes)==W::Conflict && session.permit(1,1,1,load));
	log.result=W::Saved; CHECK(store.revoke(1,yes)==W::Saved && !session.permit(1,1,1,load));
	CHECK(store.add(a,ManagerClientResource::OtpCode,5,yes)==W::Saved && session.begin(a,2,1,load));
	log.result=W::Uncertain; CHECK(store.revoke(2,yes)==W::Uncertain && !session.live(2,1,load));
	log.result=W::Saved; R::Image image{}; CHECK(!store.load(image)); CHECK(store.add(a,ManagerClientResource::OtpCode,5,yes)==W::Failed);
	Log empty; empty.state=S::Empty; ManagerClientRegistryStore<2,Log> emptyStore(empty);
	CHECK(!emptyStore.load(image) && emptyStore.add(a,ManagerClientResource::OtpCode,5,yes)==W::Failed && !empty.writes);
	Log damaged; damaged.image[0]=0; ManagerClientRegistryStore<2,Log> damagedStore(damaged); CHECK(!damagedStore.load(image));
}
int main(){ testStore(); std::cout<<"manager client registry store PASS\n"; }

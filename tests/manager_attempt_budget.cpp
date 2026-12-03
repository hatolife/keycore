#include <keycore/manager_attempt_budget.hpp>
#include <cstdlib>
#include <iostream>
using namespace keycore;
#define CHECK(x) do { if(!(x)){ std::cerr<<__LINE__<<": "<<#x<<'\n'; std::exit(1); } }while(false)
using R=ManagerAttemptResult; using V=ManagerVerifyResult;
struct Store {
	ManagerAttemptRecord record{7,1,8};
	bool readable=true, writable=true, uncertain=false;
	unsigned writes=0, failAt=0;
	bool load(ManagerAttemptRecord& out){ if(!readable){ return false; } out=record; return true; }
	bool replace(const ManagerAttemptRecord& old,const ManagerAttemptRecord& next){
		++writes;
		if(!(record==old) || !writable || writes==failAt){ return false; }
		record=next; return !uncertain;
	}
};
void testBudget(){
	Store store; unsigned calls=0; auto allow=[](){ return true; };
	auto wrong=[&](std::uint32_t generation){ CHECK(generation==7 && store.record.remaining<8); ++calls; return V::Mismatch; };
	for(unsigned i=0;i<8;++i){ ManagerAttemptBudget<Store> budget(store,8); CHECK(budget.attempt(allow,wrong)==R::Rejected); CHECK(store.record.remaining==7-i); }
	ManagerAttemptBudget<Store> budget(store,8); CHECK(budget.attempt(allow,wrong)==R::Exhausted && calls==8 && store.writes==8);
	Store s; ManagerAttemptBudget<Store> b(s,8);
	CHECK(b.attempt(allow,[](std::uint32_t){ return V::Error; })==R::VerifyError && s.record.remaining==7);
	CHECK(b.attempt(allow,[&](std::uint32_t g){ CHECK(g==7 && s.record.remaining==6); CHECK(b.attempt(allow,wrong)==R::Busy); return V::Match; })==R::Accepted && s.record.remaining==8 && s.writes==3);
	for(unsigned n=1;n<=5;++n){
		Store t; ManagerAttemptBudget<Store> x(t,8); unsigned checks=0, verified=0;
		CHECK(x.attempt([&](){ return ++checks!=n; },[&](std::uint32_t){ ++verified; return V::Match; })==R::Denied);
		CHECK(verified==(n>=4?1u:0u)); CHECK(t.record.remaining==((n==3 || n==4)?7:8));
	}
}
void testStorage(){
	auto allow=[](){ return true; }; unsigned calls=0;
	auto match=[&](std::uint32_t){ ++calls; return V::Match; };
	Store s; s.failAt=1; ManagerAttemptBudget<Store> a(s,8);
	CHECK(a.attempt(allow,match)==R::StorageError && a.faulted() && !calls && s.record.remaining==8);
	s.failAt=0; CHECK(a.attempt(allow,match)==R::StorageError && !calls);
	Store t; t.failAt=2; ManagerAttemptBudget<Store> b(t,8);
	CHECK(b.attempt(allow,match)==R::StorageError && calls==1 && t.record.remaining==7);
	Store u; u.uncertain=true; ManagerAttemptBudget<Store> c(u,8);
	CHECK(c.attempt(allow,match)==R::StorageError && calls==1 && u.record.remaining==7);
	u.uncertain=false; ManagerAttemptBudget<Store> reboot(u,8);
	CHECK(reboot.attempt(allow,[](std::uint32_t){ return V::Mismatch; })==R::Rejected && u.record.remaining==6);
	for(const auto invalid:{ManagerAttemptRecord{0,1,8},ManagerAttemptRecord{7,0,8},ManagerAttemptRecord{7,1,9},ManagerAttemptRecord{7,0xfffffffeu,8}}){
		Store v; v.record=invalid; ManagerAttemptBudget<Store> x(v,8); CHECK(x.attempt(allow,match)==R::StorageError && !v.writes && calls==1);
	}
	Store v; v.readable=false; ManagerAttemptBudget<Store> x(v,8); CHECK(x.attempt(allow,match)==R::StorageError && !v.writes && calls==1);
	Store w; ManagerAttemptBudget<Store> y(w,8); CHECK(y.attempt(allow,[&](std::uint32_t){ ++w.record.credentialGeneration; return V::Match; })==R::StorageError && w.record.remaining==7);
}
int main(){ testBudget(); testStorage(); std::cout<<"manager attempt budget tests PASS\n"; }

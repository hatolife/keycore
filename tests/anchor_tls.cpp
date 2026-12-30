#include "anchor_tls_fixture.hpp"

namespace {
template<class Task> void exchange(const std::string& path,Fault fault,Task task){
	connectAnchor(path,fault,scope,[&](Channel& channel,Lease& lease,const AnchorId& nonce){
		Anchored anchor(channel,scope,nonce);
		task(anchor,lease);
	});
}
void fresh(const std::string& path,const OwnerAnchor& expected){
	exchange(path,Fault::None,[&](Anchored& anchor,Lease&){
		OwnerAnchor head;
		CHECK(anchor.load(head) && head==expected);
	});
}
void happy(const std::string& path){
	manufacture(path);
	exchange(path,Fault::None,[&](Anchored& anchor,Lease&){
		OwnerAnchor head;
		CHECK(anchor.load(head) && head==OwnerAnchor{} && anchor.hasCommitCapacity(499) && !anchor.hasCommitCapacity(500));
		unsigned calls=0;
		auto positive=[&](){
			OwnerAnchor nested;
			CHECK(!anchor.load(nested));
			++calls; return true;
		};
		CHECK(anchor.replace(head,first,positive)==Write::Saved && calls==2);
		CHECK(anchor.load(head) && head==first && !anchor.hasCommitCapacity(499));
		CHECK(anchor.replace(head,second,[](){return false;})==Write::Denied);
		calls=0;
		CHECK(anchor.replace(head,second,[&](){ return ++calls==1; })==Write::Denied && calls==2);
		CHECK(anchor.load(head) && head==first);
		CHECK(anchor.replace(head,second,permit)==Write::Saved);
		CHECK(anchor.load(head) && head==second);
	});
	fresh(path,second);
}
void blocked(const std::string& path){
	manufacture(path);
	for(const auto fault:{Fault::NoClient,Fault::OtherClient,Fault::ForeignClient,Fault::ServerPin,Fault::ServerName}){
		exchange(path,fault,[](Anchored& anchor,Lease&){
			OwnerAnchor head=second;
			CHECK(!anchor.load(head) && head==second && !anchor.load(head));
		});
	}
	fresh(path,{});
}
void losses(const std::string& prefix){
	unsigned i=0;
	for(const auto f:{Fault::WrongScope,Fault::WrongSession,Fault::RequestNumber,Fault::WrongChallenge,Fault::WrongEcho,
			Fault::WrongPermit,Fault::Short,Fault::Extra,Fault::Random,Fault::ServerRevoked,Fault::Expired,
			Fault::OwnDate,Fault::AuthorityDate,Fault::Lost,Fault::ChangedReceipt}){
		const auto path=prefix+std::to_string(++i);
		manufacture(path);
		exchange(path,f,[&](Anchored& anchor,Lease& lease){
			OwnerAnchor head;
			CHECK(anchor.load(head) && head==OwnerAnchor{});
			unsigned count=0;
			auto guard=[&](){
				if(++count==2){
					if(f==Fault::Expired){ lease.active=false; }
					if(lease.expiry){ *lease.expiry=2000; }
				}
				return true;
			};
			CHECK(anchor.replace(head,first,guard)==Write::Uncertain);
			CHECK(count==1 || count==2);
			CHECK(!anchor.load(head) && anchor.replace(head,first,permit)==Write::Failed);
			CHECK(anchor.reconcile()==AnchorResolution::Blocked);
		});
		fresh(path,(f==Fault::Lost || f==Fault::ChangedReceipt)?first:OwnerAnchor{});
	}
}
void conflict(const std::string& path){
	manufacture(path);
	exchange(path,Fault::None,[&](Anchored& anchor,Lease&){
		OwnerAnchor head;
		CHECK(anchor.load(head) && head==OwnerAnchor{});
		Storage writer{path};
		IndependentAnchor<Storage> other(writer,scope,id(77));
		CHECK(other.load(head) && other.replace(head,first,permit)==Write::Saved);
		unsigned calls=0;
		CHECK(anchor.replace(head,value(1,4),[&](){ ++calls; return true; })==Write::Conflict);
		CHECK(calls==1 && !anchor.load(head));
	});
	fresh(path,first);
}
}
int main(int argc,char** argv){
	CHECK(argc==2);
	std::signal(SIGPIPE,SIG_IGN);
	const std::string p=argv[1];
	happy(p+"-ok"); blocked(p+"-peer"); losses(p+"-fail-"); conflict(p+"-race");
	std::cout<<"Mbed TLS / OpenSSL mTLS / SQLite: CAS, final denial, recheck, 5 peer and 15 protocol or expiry failures, conflict PASS\n";
}

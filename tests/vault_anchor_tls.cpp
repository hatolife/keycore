#include "anchor_tls_identity.hpp"
#include "large_vault_fixture.hpp"
#include "../keycore/platform/rp2350/vault_owner_log.hpp"

namespace {
using namespace keycore::rp2350;
using large_fixture::Flash;
using large_fixture::Fixture;
using large_fixture::Key;
using large_fixture::Word;
struct Random {
	bool operator()(Byte* p,std::size_t n){ return n && n<=32 && RAND_bytes(p,static_cast<int>(n))==1; }
};
using Owner=VaultOwnerLog<Flash,Channel>;
using Vault=LargeVault<Flash,Anchored,Random>;
using Status=VaultStatus;
// 保管庫本体と所有者情報で別々のアンカー接続を使う。両者が同時に確定するとは仮定しない。
struct Device {
	Fixture f;
	DeviceKeys keys;
	Random rng;
	const AnchorScope files=f.scope();
	AnchorScope control=f.scope();
	AnchorIdentity identity{keys,files};
	large_fixture::Storage records,users;
	const std::string base;
	explicit Device(std::string path):base(path){
		CHECK(keys.start(device_fixture::boot(f.enrollment.device),f.enrollment,f.page));
		control.purpose=AnchorPurpose::Owner; ++control.object;
		identity.prepare(rng);
		manufacture(base+"-users",control);
		manufacture(base+"-files",files);
		users.data.resize(2*large_fixture::Sector);
	}
	template<class Task> void user(Fault fault,Task task){
		connectAnchor(base+"-users",fault,control,[&](Channel& channel,Lease& grant,const AnchorId& nonce){
			Flash flash{users};
			Owner owner(flash,channel,keys,control,nonce,f.vault,5);
			task(owner,grant);
		},identity);
	}
	template<class Task> void both(Fault fault,Task task){
		user(Fault::None,[&](Owner& owner,Lease& ownerGrant){
			connectAnchor(base+"-files",fault,files,[&](Channel& channel,Lease& grant,const AnchorId& nonce){
				Flash flash{records};
				Anchored anchor(channel,files,nonce);
				Vault vault(flash,anchor,rng,keys,f.vault,files);
				task(owner,vault,ownerGrant,grant);
			},identity);
		});
	}
	void checkOwner(Byte remaining){
		user(Fault::None,[&](Owner& owner,Lease&){
			Owner::Status s;
			CHECK(owner.status(s,permit) && s.generation==1 && s.attempts==remaining && s.recovery==5);
		});
	}
	void begin(){
		user(Fault::None,[&](Owner& owner,Lease&){
			auto confirm=[&](const VaultBinding& b,const Key& token){
				return b.vault==f.vault && b.generation==1 && vault_wrap_detail::nonzero(token);
			};
			CHECK(owner.enroll(f.factor.data(),32,ManagerKdfMin,rng,permit,permit,confirm));
		});
		both(Fault::None,[&](Owner& owner,Vault& vault,Lease&,Lease&){
			CHECK(owner.use(1,f.factor.data(),32,permit,[&](const Key& dek){
				return vault.initialize(dek,permit)==Status::Ok && put(vault,1,dek)==Status::Ok;
			}));
		});
	}
	Status put(Vault& vault,Word generation,const Key& dek){
		const auto& secret=generation%2?f.other:f.dek;
		vault_directory::Format::Records r{{{1,f.vault.data(),16},{2},{3,secret.data(),32},{4}}};
		return vault.put(generation,192,r,VaultHistory::Retain,dek,permit);
	}
	struct Delivery {
		Lease& user;
		Lease& files;
		VaultDataBinding target;
		unsigned revoke;
		bool used=false;
		bool operator()(){ return user.active && files.active; }
		bool bound(const AnchorId& v,Word version,unsigned index){
			return !used && v==target.vault && version==target.generation && index==target.record && (*this)();
		}
		bool consume(const AnchorId& v,Word version,unsigned index){
			if(!bound(v,version,index)){ return false; }
			used=true;
			if(revoke==1){ user.active=false; }
			if(revoke==2){ files.active=false; }
			return true;
		}
	};
	void read(Word version,unsigned revoke=0,bool corrupt=false){
		both(Fault::None,[&](Owner& owner,Vault& vault,Lease& userGrant,Lease& fileGrant){
			Delivery consent{userGrant,fileGrant,{f.vault,192,version},revoke};
			unsigned count=0;
			bool opened=owner.use(1,f.factor.data(),32,permit,[&](const Key& dek){
				return vault.use(version,192,dek,consent,[&](const Byte* p,std::size_t n){
					CHECK(consent.used && consent() && !count++ && n==32);
					CHECK(!mbedtls_ct_memcmp(p,version%2?f.dek.data():f.other.data(),n));
					return true;
				})==Status::Ok;
			});
			CHECK(opened==(!revoke && !corrupt) && count==static_cast<unsigned>(opened) && consent.used!=corrupt);
		});
	}
};
void evaluate(Device& d){
	d.begin();
	d.checkOwner(5);
	Word version=2;
	d.read(version);
	d.read(version,1);
	d.read(version,2);
	const auto initialRecords=d.records;
	const auto initialUsers=d.users;
	for(auto fault:{Fault::Lost,Fault::ChangedReceipt,Fault::Short,Fault::WrongChallenge,Fault::WrongPermit,Fault::ServerRevoked}){
		const bool saved=fault==Fault::Lost || fault==Fault::ChangedReceipt;
		d.user(fault,[&](Owner& owner,Lease&){
			CHECK(!owner.use(1,d.f.factor.data(),32,permit,[](const Key&){ CHECK(false); return true; }));
			CHECK(owner.uncertain());
		});
		d.checkOwner(saved?4:5);
		d.both(fault,[&](Owner& owner,Vault& vault,Lease&,Lease&){
			bool visited=false;
			CHECK(!owner.use(1,d.f.factor.data(),32,permit,[&](const Key& dek){
				visited=true;
				CHECK(d.put(vault,version,dek)==Status::Uncertain);
				return false;
			}) && visited);
		});
		if(saved){ ++version; }
		d.checkOwner(5);
		d.read(version);
	}
	auto current=d.records;
	d.records=initialRecords;
	d.read(version,0,true);
	d.records=current;
	d.read(version);
	d.users=initialUsers;
	d.user(Fault::None,[&](Owner& owner,Lease&){
		Owner::Status s;
		CHECK(!owner.status(s,permit) && !s.generation);
	});
}
}
int main(int argc,char** argv){
	CHECK(argc==2);
	std::signal(SIGPIPE,SIG_IGN);
	Device device(std::string(argv[1])+"-vault");
	evaluate(device);
	std::cout<<"Owner and data on separate mTLS anchors: 12 interrupted commits, 2 revocations, reopen and stale flash PASS\n";
}

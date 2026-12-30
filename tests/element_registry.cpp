#include "se050_fixture.hpp"
#include "element_store.hpp"

namespace {
bool allow(){ return true; }
bool approved(const Se050Registration&){ return true; }
struct Device {
	DeviceKeys keys;
	Control control;
	const AnchorScope scope;
	Nonces random;
	Protection auth;
	ElementFlash flash;
	ElementChannel channel;
	unsigned ticket=0;
	Wire chip;
	explicit Device(const Byte* input):scope(elementScope(input)),auth(keys,scope,random){
		CHECK(startDevice(input,keys,control));
	}
	AnchorId fresh(){
		AnchorId id{};
		vault_data_detail::put32(id.data(),++ticket);
		return id;
	}
	void enrolled(){
		Registry reg(flash,auth,channel,scope,fresh(),profile().identity);
		CHECK(reg.enroll(control.registration,approved) && !reg.open() && !reg.enroll(control.registration,approved));
		CHECK(channel.head.revision==1 && flash.operations==7);
	}
};
struct Session {
	Device& device;
	Authority policy;
	Registry reg;
	Se050P256<Wire> driver;
	RegisteredElement<Se050P256<Wire>,Registry> guarded;
	FidoElement<decltype(guarded),Authority> service;
	ElementOutput out;
	explicit Session(Device& d):device(d),reg(d.flash,d.auth,d.channel,d.scope,d.fresh(),profile().identity),
		driver(d.chip,profile()),guarded(driver,reg),service(guarded,policy,{PresenceMode::Key,1,0},1){
		Se050Capacity capacity;
		CHECK(reg.open() && driver.probe(capacity));
	}
	R run(){
		for(unsigned i:{0,0,1,1,0,0}){
			policy.sample.now+=20; policy.sample.keys=i;
			out.signature.size=1;
			const auto r=service.poll(out);
			if(r==R::Waiting || r==R::Fault || r==R::Denied){ CHECK(clear(out)); }
			if(r!=R::Waiting){ return r; }
		}
		CHECK(false); return R::Waiting;
	}
	R generate(){
		policy.expected=ElementOperation::Generate;
		CHECK(service.beginGenerate(credential(),1000)); return run();
	}
	R remove(const ElementHandle& h){
		policy.expected=ElementOperation::Delete; policy.registered=h;
		CHECK(service.beginDelete(h,1000)); return run();
	}
	R sign(const ElementHandle& h){
		policy.expected=ElementOperation::Assert; policy.registered=h;
		CHECK(service.beginAssertion(h,data(),client(),1000)); return run();
	}
	bool absent(){
		ElementHandle h=out.created;
		return !reg.find(credential().credential,h) && h==ElementHandle{};
	}
	ElementHandle pending(Mode expected){
		ElementHandle h; Mode actual{};
		CHECK(reg.pending(0,actual,h) && actual==expected && h.key==credential() && absent());
		return h;
	}
	ElementHandle active(){
		ElementHandle h;
		CHECK(reg.find(credential().credential,h) && h.key==credential() && h.point[0]==4);
		return h;
	}
	void next(std::uint32_t id){
		std::uint32_t n=4;
		CHECK(reg.nextObject(n)==(id!=0) && n==id);
	}
};
void bounds(const Byte* input){
	Device d(input);
	auto id=profile().identity;
	Registry empty(d.flash,d.auth,d.channel,d.scope,d.fresh(),id);
	CHECK(!empty.open() && !empty.enroll(d.control.registration,approved));
	Registry denied(d.flash,d.auth,d.channel,d.scope,d.fresh(),id);
	CHECK(!denied.enroll(d.control.registration,[](const auto&){ return false; }) && !d.flash.operations);
	d.enrolled();
	for(const auto& sector:d.flash.sectors){
		const auto& r=d.control.registration.image.bytes;
		CHECK(std::search(sector.begin(),sector.end(),r.begin(),r.end())==sector.end());
	}
	Registry existing(d.flash,d.auth,d.channel,d.scope,d.fresh(),id);
	CHECK(!existing.enroll(d.control.registration,approved));
	for(unsigned i=0;i<8;++i){
		auto who=id; auto scope=d.scope;
		switch(i){
		case 0:who.epoch++; break;
		case 1:who.chip[0]++; break;
		case 2:who.principal++; break;
		case 3:who.board[0]++; break;
		case 4:scope.purpose=AnchorPurpose::Client; break;
		case 5:scope.object++; break;
		case 6:scope.device[0]++; break;
		case 7:who.principal=0; break;
		}
		Registry wrong(d.flash,d.auth,d.channel,scope,d.fresh(),who);
		CHECK(!wrong.open());
	}
	Session first(d); first.next(0x4b430001);
	const auto original=d.flash;
	CHECK(first.generate()==R::Created);
	auto h=first.active(); CHECK(h==first.out.created);
	CHECK(first.sign(h)==R::Signed && d.channel.head.revision==3);
	auto impostor=h; impostor.point[7]^=1;
	CHECK(first.sign(impostor)==R::Fault && d.chip.signCount==1);
	const auto registered=d.flash;
	d.flash=original;
	Registry stale(d.flash,d.auth,d.channel,d.scope,d.fresh(),id);
	CHECK(!stale.open());
	d.flash=registered;
	d.flash.unreadable=true;
	Registry broken(d.flash,d.auth,d.channel,d.scope,d.fresh(),id);
	CHECK(!broken.open());
	d.flash.unreadable=false;
	CHECK(!broken.open());
	for(unsigned i=0;i<1536;++i){
		d.flash.sectors[0][i]^=1;
		Registry altered(d.flash,d.auth,d.channel,d.scope,d.fresh(),id);
		CHECK(!altered.open());
		d.flash.sectors[0][i]^=1;
	}
	Session again(d); CHECK(again.active()==h);
	CHECK(again.remove(h)==R::Deleted && d.channel.head.revision==5 && again.absent());
	again.next(0x4b430002);
	CHECK(again.sign(h)==R::Fault && d.chip.signCount==1);
	Session other(d);
	CHECK(other.generate()==R::Fault && d.chip.generateCount==1);
	CHECK(d.channel.head.revision==5);
	d.flash=registered;
	Registry restored(d.flash,d.auth,d.channel,d.scope,d.fresh(),id);
	CHECK(!restored.open());
}
void cuts(const Byte* input){
	for(unsigned step=0;step<28;++step){
		Device d(input); d.enrolled(); d.flash.cut=8+step;
		Session a(d);
		if(step<14){ CHECK(a.generate()==R::Fault); }
		else{
			CHECK(a.generate()==R::Created);
			CHECK(a.remove(a.active())==R::Fault);
		}
		CHECK(d.flash.operations==d.flash.cut);
		Session b(d);
		switch(step/7){
		case 0:b.next(0x4b430001); CHECK(b.absent() && !d.chip.generateCount); break;
		case 1:CHECK(b.guarded.reconcile(b.pending(Mode::Creating),allow)==Resolve::Orphaned); break;
		case 2:CHECK(b.sign(b.active())==R::Signed && !d.chip.deleteCount); break;
		case 3:CHECK(b.guarded.reconcile(b.pending(Mode::Deleting),allow)==Resolve::Absent); break;
		}
	}
	for(unsigned fail=2;fail<=5;++fail){
		for(bool committed:{false,true}){
			Device d(input); d.enrolled();
			(committed?d.channel.after:d.channel.before)=fail;
			Session a(d);
			if(fail<=3){ CHECK(a.generate()==R::Fault); }
			else{ CHECK(a.generate()==R::Created && a.remove(a.active())==R::Fault); }
			CHECK(d.channel.head.revision==fail-1+committed);
			CHECK(d.chip.generateCount==(fail>2?1u:0u) && d.chip.deleteCount==(fail>4?1u:0u));
			d.channel.after=d.channel.before=0;
			Session b(d);
			switch(d.channel.head.revision){
			case 1:b.next(0x4b430001); break;
			case 2:CHECK(b.guarded.reconcile(b.pending(Mode::Creating),allow)==
				(fail==2?Resolve::Absent:Resolve::Orphaned)); break;
			case 3:CHECK(b.sign(b.active())==R::Signed); break;
			case 4:CHECK(b.guarded.reconcile(b.pending(Mode::Deleting),allow)==
				(fail==4?Resolve::NeedsApproval:Resolve::Absent)); break;
			case 5:CHECK(b.absent()); b.next(0x4b430002); break;
			default:CHECK(false);
			}
		}
	}
}
void loss(const Byte* input){
	for(unsigned at:{3,4,5,6,9,10}){
		Device d(input); d.enrolled();
		Session a(d);
		d.chip.fault=Wire::Lose; d.chip.faultAt=at;
		if(at<=6){ CHECK(a.generate()==R::Fault); }
		else{ CHECK(a.generate()==R::Created && a.remove(a.active())==R::Fault); }
		d.chip.fault=Wire::None;
		Session b(d);
		const auto h=b.pending(at<=6?Mode::Creating:Mode::Deleting);
		auto bad=h; ++bad.key.generation;
		CHECK(b.guarded.reconcile(bad,allow)==Resolve::Blocked);
		CHECK(b.guarded.reconcile(h,[](){ return false; })==Resolve::Blocked);
		const auto result=b.guarded.reconcile(h,allow);
		if(at<=6){
			CHECK(result==(at==3?Resolve::Absent:Resolve::Orphaned));
			CHECK(!d.chip.deleteCount && !d.chip.signCount);
			b.next(0x4b430002);
		}else{ CHECK(result==Resolve::Absent && d.chip.deleteCount==1); }
		CHECK(b.absent());
	}
	Device d(input); d.enrolled(); Session a(d);
	CHECK(a.generate()==R::Created);
	auto h=a.active();
	d.chip.fault=Wire::NoDelete;
	CHECK(a.remove(h)==R::Fault);
	d.chip.fault=Wire::None;
	Session b(d);
	CHECK(b.pending(Mode::Deleting)==h && b.guarded.reconcile(h,allow)==Resolve::NeedsApproval);
	CHECK(b.sign(h)==R::Fault && !d.chip.signCount && d.chip.deleteCount==1);
	Session c(d);
	CHECK(c.remove(h)==R::Deleted && d.chip.deleteCount==2 && c.absent());
}
// 既存の1件専用の模擬チップをID別に分け、同一台帳上の取り違えを検査する。
struct Inventory {
	Wire objects[10];
	bool authenticated(const ElementIdentity& identity,const std::array<Byte,16>& session) const{
		return objects[0].authenticated(identity,session);
	}
	bool exchange(const Byte* tx,std::size_t n,Byte* rx,std::size_t cap,std::size_t& size){
		if(tx[1]==4 && (tx[3]==0x20 || tx[3]==0x22)){ return objects[0].exchange(tx,n,rx,cap,size); }
		const auto pos=tx[1]==1?27u:7u;
		CHECK(n>=pos+4 && tx[pos]==0x4b && tx[pos+1]==0x43 && !tx[pos+2]);
		const auto id=tx[pos+3];
		CHECK(id && id<10);
		Bytes data(tx,tx+n);
		data[pos+3]=1;
		return objects[id].exchange(data.data(),n,rx,cap,size);
	}
};
struct Permissions {
	// 固定の試験要求のみ。独立カウンターは0129の結合試験で扱う。
	template<class Check,class Sign> bool assertion(const ElementRequest&,Check,Sign sign){ return sign(); }
	ElementInput sample{0,9,0,true,false};
	ElementHandle wanted{};
	ElementOperation action{};
	ElementInput input() const{ return sample; }
	bool allows(const ElementRequest& r) const{
		return r.operation==action && r.handle==wanted && r.usbGeneration==sample.usbGeneration &&
			(action!=ElementOperation::Assert || (r.userVerified==wanted.key.requireUv && r.digest==digest(r.userVerified?5:1)));
	}
};
void capacity(const Byte* input){
	Device d(input); d.enrolled();
	Inventory inventory;
	Registry registry(d.flash,d.auth,d.channel,d.scope,d.fresh(),profile().identity);
	CHECK(registry.open());
	Se050P256<Inventory> chip(inventory,profile());
	Se050Capacity cap;
	CHECK(chip.probe(cap));
	RegisteredElement<decltype(chip),Registry> driver(chip,registry);
	Permissions policy;
	FidoElement<decltype(driver),Permissions> service(driver,policy,{PresenceMode::Key,1,0},1);
	ElementOutput out;
	auto approve=[&](){
		for(unsigned i:{0,0,1,1,0,0}){
			policy.sample.now+=20; policy.sample.keys=i;
			auto result=service.poll(out);
			if(result!=R::Waiting){ return result; }
			CHECK(clear(out));
		}
		return R::Waiting;
	};
	auto plan=[&](const ElementHash& rp,const ElementHash* excluded,std::size_t n,ElementPlan status,
			std::uint32_t target=0){
		ElementIdentity identity=profile().identity;
		std::uint32_t object=1;
		CHECK(registry.plan(rp,excluded,n,identity,object)==status);
		CHECK(object==target && identity==(target?profile().identity:ElementIdentity{}));
	};
	auto create=[&](unsigned i){
		std::uint32_t object=0;
		CHECK(registry.nextObject(object) && object==0x4b430000u+i);
		policy.action=ElementOperation::Generate;
		auto key=credential();
		key.object=object; key.credential[0]=i; key.requireUv=i%2;
		plan(key.rp,&key.credential,1,ElementPlan::Available,object);
		policy.wanted={key,{}};
		CHECK(service.beginGenerate(key,1000) && approve()==R::Created && out.created.key==key);
		return out.created;
	};
	std::array<ElementHandle,8> handles;
	const auto rp=credential().rp;
	plan(rp,nullptr,1,ElementPlan::Blocked);
	plan({},nullptr,0,ElementPlan::Blocked);
	for(unsigned i=0;i<Registry::capacity();++i){
		handles[i]=create(i+1);
		const auto& id=handles[i].key.credential;
		plan(rp,&id,1,ElementPlan::Excluded);
		if(i==0){ plan(client(),&id,1,ElementPlan::Available,0x4b430002); }
	}
	plan(rp,nullptr,0,ElementPlan::Blocked);
	std::uint32_t noRoom=1;
	CHECK(!registry.nextObject(noRoom) && !noRoom);
	for(const auto& h:handles){
		ElementHandle found;
		CHECK(registry.find(h.key.credential,found) && found==h);
		policy.wanted=h; policy.action=ElementOperation::Assert;
		if(h.key.requireUv){ CHECK(!service.beginAssertion(h,data(),client(),1000)); }
		CHECK(service.beginAssertion(h,data(h.key.requireUv?5:1),client(),1000) && approve()==R::Signed);
		CHECK(inventory.objects[h.key.object&0xffffu].signCount==1);
		for(const auto& sector:d.flash.sectors){
			auto hidden=[&](const auto& bytes){
				return std::search(sector.begin(),sector.end(),bytes.begin(),bytes.end())==sector.end();
			};
			CHECK(hidden(h.point) && hidden(h.key.rp) && hidden(h.key.credential));
		}
	}
	const auto prior=handles[2];
	policy.wanted=prior; policy.action=ElementOperation::Delete;
	CHECK(service.beginDelete(prior,1000) && approve()==R::Deleted);
	plan(rp,&prior.key.credential,1,ElementPlan::Available,0x4b430009);
	handles[2]=create(9);
	Registry reopened(d.flash,d.auth,d.channel,d.scope,d.fresh(),profile().identity);
	ElementHandle found;
	CHECK(reopened.open() && !reopened.find(prior.key.credential,found));
	for(const auto& h:handles){ CHECK(reopened.find(h.key.credential,found) && found==h); }
	CHECK(!reopened.nextObject(noRoom) && !noRoom);
}
void interruption(const Byte* input){
	for(unsigned i:{2,3,4,5}){
		Device d(input); d.enrolled();
		d.random.deny=i;
		Session a(d);
		if(i<4){ CHECK(a.generate()==R::Fault); }
		else{ CHECK(a.generate()==R::Created && a.remove(a.active())==R::Fault); }
		CHECK(d.channel.head.revision==i-1 && d.flash.operations==7*(i-1));
		Session b(d);
		if(i==2){ b.next(0x4b430001); }
		if(i==3){ CHECK(b.guarded.reconcile(b.pending(Mode::Creating),allow)==Resolve::Orphaned); }
		if(i==4){ CHECK(b.sign(b.active())==R::Signed); }
		if(i==5){ CHECK(b.guarded.reconcile(b.pending(Mode::Deleting),allow)==Resolve::Absent); }
	}
	Device d(input); d.enrolled(); Session a(d);
	unsigned blocked=0;
	d.chip.after=[&](unsigned){
		std::uint32_t next=0;
		CHECK(a.absent() && !a.reg.nextObject(next) && !next); ++blocked;
	};
	CHECK(a.generate()==R::Created && blocked==4);
	auto h=a.active();
	d.chip.after=[&](unsigned at){ if(at==9){ d.channel.current=false; } };
	CHECK(a.sign(h)==R::Fault && d.chip.signCount==1 && a.absent());
}
// 未確定の生成・削除も1件として扱う。空になってからの交代でも次のオブジェクト番号を戻さない。
void rotation(const Byte* input){
	for(unsigned phase=0;phase<4;++phase){
		Device d(input); d.enrolled();
		Session a(d);
		if(phase==0){ d.channel.after=2; }
		if(phase==2){ d.channel.after=4; }
		const auto generated=a.generate();
		CHECK(generated==(phase==0?R::Fault:R::Created));
		if(phase>=2){ CHECK(a.remove(a.active())==(phase==2?R::Fault:R::Deleted)); }
		auto id=profile().identity;
		++id.principal; ++id.epoch;
		SecretBuffer<16> secret;
		std::copy_n(input+SealedBytes,16,secret.data());
		secret.data()[1]^=1;
		Se050Registration next;
		CHECK(Link::protect(d.keys,next,id,profile().version,secret,d.random));
		Registry reg(d.flash,d.auth,d.channel,d.scope,d.fresh(),profile().identity);
		CHECK(reg.open() && reg.phase()==ElementChange::Active);
		const auto ops=d.flash.operations;
		unsigned calls=0;
		auto permit=[&](ElementStep step,const auto& from,const auto& to){
			++calls;
			return step==ElementStep::Prepare && from==d.control.registration && to==next;
		};
		CHECK(reg.prepareReplacement(next,permit)==(phase==3));
		if(phase!=3){ CHECK(!calls && d.flash.operations==ops && reg.phase()==ElementChange::Active); }
		else{ CHECK(calls && reg.phase()==ElementChange::Proving); }
	}
}
void exhaustion(const Byte* input){
	for(bool deletion:{false,true}){
		Device d(input); d.enrolled(); Session a(d);
		if(deletion){ CHECK(a.generate()==R::Created); }
		const auto ops=d.flash.operations;
		d.channel.remaining=2; a.next(0);
		CHECK((deletion?a.remove(a.active()):a.generate())==R::Fault);
		CHECK(d.flash.operations==ops && !d.chip.deleteCount && d.chip.generateCount==(deletion?1u:0u));
	}
}
}
int main(){
	SecretBuffer<SealedBytes+16> input;
	CHECK(std::cin.read(reinterpret_cast<char*>(input.data()),input.size()) && std::cin.peek()==EOF);
	bounds(input.data()); cuts(input.data()); loss(input.data()); exhaustion(input.data());
	capacity(input.data()); interruption(input.data()); rotation(input.data());
	std::cout<<"Element registry: 1536 mutations, 28 flash cuts, 8 CAS losses, response loss, 8 slots, rotation eligibility, RNG failure and exhaustion PASS\n";
}

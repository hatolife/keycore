#include "anchor_tls_fixture.hpp"
#include "se050_applet.hpp"
#include "se050_t1_peer.hpp"
#include "element_store.hpp"
#include "../keycore/auth/element/approved_element.hpp"
#include "../keycore/platform/rp2350/assertion_gateway.hpp"

namespace {
struct Entropy {
	unsigned calls=0;
	bool operator()(Byte* out,std::size_t n){
		CHECK(n==12 || n==24); ++calls;
		return RAND_bytes(out,static_cast<int>(n))==1;
	}
};
using Seal=DeviceKeys::ElementLog<Entropy>;
using Ledger=ElementRegistry<ElementFlash,Seal,Channel>;
using Bus=Se050T1Element<Peer>;
using Driver=ApprovedElement<Ledger,Bus,Control,Entropy>;
using Service=FidoElement<Driver,Authority>;
using Gateway=AssertionGateway<Service,Ledger>;

// 本体側のFlash、別プロセスのアンカー、模擬アプレットの鍵はそれぞれ別に維持する。
struct Device {
	const AnchorScope binding;
	const std::string path;
	DeviceKeys keys;
	Control control;
	Source source;
	Wire objects;
	ElementFlash flash;
	Entropy nonce,random;
	Seal seal;
	Authority policy;
	DeviceKeys::TlsImage sealed{};
	VaultDataBinding clientBinding() const{ return {binding.device,0x4b434154u,binding.generation}; }
	// 使い捨ての試験用証明書に対応する鍵を製造時にだけ取り込み、通常は個体鍵で復元する。
	void prepareClient(){
		mbedtls_pk_context identity;
		mbedtls_pk_init(&identity);
		auto fill=[](void*,Byte* p,std::size_t n){ return n<=1024 && RAND_bytes(p,static_cast<int>(n))==1?0:-1; };
		CHECK(!mbedtls_pk_parse_keyfile(&identity,"registered.key",nullptr,fill,nullptr));
		CHECK(mbedtls_pk_can_do(&identity,MBEDTLS_PK_ECKEY));
		SecretBuffer<32> scalar;
		std::size_t size=0;
		CHECK(!mbedtls_ecp_write_key_ext(mbedtls_pk_ec(identity),&size,scalar.data(),scalar.size()) && size==32);
		mbedtls_pk_free(&identity);
		CHECK(keys.protect(sealed,clientBinding(),scalar,nonce));
		scalar.clear();
		auto changed=sealed;
		changed.record.bytes.back()^=1;
		CHECK(!keys.recover(scalar,clientBinding(),changed));
		auto wrong=clientBinding(); ++wrong.generation;
		CHECK(!keys.recover(scalar,wrong,sealed));
	}
	struct Credential {
		Device& device;
		bool operator()(const std::string& name,mbedtls_pk_context& key,mbedtls_ctr_drbg_context& rng) const{
			SecretBuffer<32> scalar;
			if(name!="registered" || !device.keys.recover(scalar,device.clientBinding(),device.sealed) ||
				mbedtls_pk_setup(&key,mbedtls_pk_info_from_type(MBEDTLS_PK_ECKEY))){ return false; }
			auto* ec=mbedtls_pk_ec(key);
			return !mbedtls_ecp_read_key(MBEDTLS_ECP_DP_SECP256R1,ec,scalar.data(),scalar.size()) &&
				!mbedtls_ecp_keypair_calc_public(ec,mbedtls_ctr_drbg_random,&rng);
		}
	};
	Device(const Byte* input,const std::string& name):binding(elementScope(input)),path(name),seal(keys,binding,nonce){
		CHECK(startDevice(input,keys,control));
		source.secret.assign(input+SealedBytes,input+SealedBytes+16);
		prepareClient();
		manufacture(path,binding);
	}
	template<class Action> void session(Fault fault,Action act){
		connectAnchor(path,fault,binding,[&](Channel& channel,Lease& lease,const AnchorId& id){
			Ledger ledger(flash,seal,channel,binding,id,profile().identity);
			act(ledger,lease);
		},Credential{*this});
	}
	void commission(){
		session(Fault::None,[&](Ledger& ledger,Lease&){
			CHECK(ledger.enroll(control.registration,[&](const auto& r){ return control.current(r); }));
		});
	}
	void head(unsigned revision){
		connectAnchor(path,Fault::None,binding,[&](Channel& channel,Lease&,const AnchorId& id){
			Anchored state(channel,binding,id);
			OwnerAnchor current;
			CHECK(state.load(current) && current.revision==revision && state.hasCommitCapacity(499-revision) &&
				!state.hasCommitCapacity(500-revision));
		},Credential{*this});
	}
	using Operation=ElementOperation;
	enum class Stop { None, Reject, NoScan, Early, Late, Disconnect, AfterClose, Timeout };
	R run(Operation op,Stop stop=Stop::None,Fault fault=Fault::None){
		R status=R::Waiting;
		session(fault,[&](Ledger& ledger,Lease& lease){
			CHECK(ledger.open());
			Peer peer;
			peer.selected=profile().version;
			Applet app(source);
			app.retained=&objects;
			peer.session=[&](const Bytes& request){
				++app.transfers;
				Bytes out=app.evaluate(request);
				if(stop==Stop::Early && app.transfers==3){ policy.valid=false; }
				if(stop==Stop::Late && objects.signCount>0 && op==Operation::Assert && app.transfers==9){ lease.active=false; }
				if(stop==Stop::Timeout && app.transfers==9){ policy.sample.now=30000; }
				if(stop==Stop::Disconnect && app.transfers==4){ ++policy.sample.usbGeneration; }
				return out;
			};
			peer.enter=[&](){ if(stop==Stop::AfterClose && peer.halted && peer.pulses==1){ lease.active=false; } };
			Bus access(peer);
			Driver driver(ledger,access,control,random);
			Service service(driver,policy,{PresenceMode::Key,1,0},1);
			Gateway gateway(service,ledger);
			std::uint32_t ticket=0;
			AssertionPacket packet{{1,1,0}};
			const auto auth=data(); const auto hash=client(); const auto key=credential();
			std::copy(key.credential.begin(),key.credential.end(),packet.begin()+3);
			std::copy(auth.begin(),auth.end(),packet.begin()+35);
			std::copy(hash.begin(),hash.end(),packet.begin()+72);
			policy.expected=op; policy.sample={0,9,0,true,false}; policy.valid=true;
			const auto calls=random.calls;
			switch(op){
			case Operation::Generate:CHECK(service.beginGenerate(key,30000)); break;
			case Operation::Assert:ticket=gateway.begin(packet); CHECK(ticket); break;
			case Operation::Delete:CHECK(service.beginDelete(policy.registered,30000)); break;
			}
			CHECK(!peer.pulses && !peer.frames && !app.transfers && random.calls==calls);
			AssertionReply reply{};
			ElementOutput out;
			// 模擬時刻で3秒待つ。走査を止めた場合は承認できず通信も始めない。
			if(stop==Stop::NoScan){ policy.sample.now=3000; }
			else{
				for(unsigned i=0;i<150;++i){
					policy.sample.now+=20;
					if(ticket){ CHECK(gateway.poll(ticket,reply)==1); }
					else{ CHECK(service.poll(out)==R::Waiting); }
					CHECK(clear(out) && reply==AssertionReply{} && !peer.pulses && !peer.frames && random.calls==calls);
				}
			}
			unsigned samples=0;
			for(unsigned k:{0,0,1,1,0,0}){
				policy.sample.now+=20; policy.sample.keys=k;
				if(stop==Stop::Reject && samples==1){ policy.sample.settings=true; }
				++samples;
				if(ticket){
					auto result=gateway.poll(ticket,reply);
					CHECK(result<=2);
					status=result==2?R::Signed:result==1?R::Waiting:R::Denied;
				}else{ status=service.poll(out); }
				if(status!=R::Waiting){ break; }
				CHECK(clear(out) && reply==AssertionReply{} && !peer.pulses && !app.transfers && random.calls==calls);
			}
			CHECK(peer.halted && !peer.ena);
			if(stop==Stop::Reject || stop==Stop::NoScan){
				CHECK(!peer.pulses && !app.transfers && random.calls==calls && status==R::Denied);
			}else{
				CHECK(samples==6 && peer.pulses==2 && random.calls==calls+1);
			}
			if(status==R::Created){ policy.registered=out.created; }
			else if(status==R::Signed){
				ElementSignature signature;
				CHECK(reply[0]>=8 && reply[0]<=72);
				signature.size=reply[0]; std::copy_n(reply.begin()+1,signature.size,signature.der.begin());
				ElementEs256Verifier verifier;
				CHECK(verifier.load(policy.registered.point) && verifier.verify(digest(),signature));
			}else{ CHECK(reply==AssertionReply{} && clear(out)); }
			if(ticket){ CHECK(!gateway.poll(ticket,reply) && reply==AssertionReply{}); }
		});
		return status;
	}
};
using Op=Device::Operation;
using Stop=Device::Stop;

void operations(const Byte* input,const std::string& path){
	Device d(input,path); d.commission(); d.head(1);
	CHECK(d.run(Op::Generate,Stop::Reject)==R::Denied && !d.objects.generateCount);
	CHECK(d.run(Op::Generate)==R::Created && d.objects.generateCount==1);
	d.head(3);
	const auto registered=d.flash;
	// 鍵の封印が破損した場合、試験用の鍵ファイルを代用しない。
	d.sealed.record.bytes.back()^=1;
	d.session(Fault::NoKey,[](Ledger& ledger,Lease&){ CHECK(!ledger.open()); });
	d.sealed.record.bytes.back()^=1;
	d.head(3);
	CHECK(d.run(Op::Assert,Stop::Reject)==R::Denied && d.run(Op::Assert,Stop::NoScan)==R::Denied);
	CHECK(d.run(Op::Assert,Stop::Early)==R::Denied);
	CHECK(d.run(Op::Assert,Stop::Disconnect)==R::Denied && !d.objects.signCount);
	CHECK(d.run(Op::Assert,Stop::Late)==R::Denied && d.objects.signCount==1);
	CHECK(d.run(Op::Assert,Stop::AfterClose)==R::Denied && d.objects.signCount==2);
	CHECK(d.run(Op::Assert,Stop::Timeout)==R::Denied && d.objects.signCount==3);
	CHECK(d.run(Op::Assert)==R::Signed && d.objects.signCount==4);
	d.head(3);
	CHECK(d.run(Op::Delete)==R::Deleted && d.objects.deleteCount==1);
	d.head(5);
	d.flash=registered;
	d.session(Fault::None,[](Ledger& ledger,Lease&){ CHECK(!ledger.open()); });
}
// 確定結果が不明な場合、チップ操作は開始せず別のTLSと保護通信で状態を照合する。
void lost(const Byte* input,const std::string& prefix){
	unsigned n=0;
	for(auto f:{Fault::Lost,Fault::ChangedReceipt,Fault::WrongSession,Fault::WrongScope,
			Fault::WrongChallenge,Fault::ServerRevoked}){
		Device d(input,prefix+std::to_string(++n));
		d.commission();
		CHECK(d.run(Op::Generate,Stop::None,f)==R::Fault && !d.objects.generateCount);
		const bool saved=f==Fault::Lost || f==Fault::ChangedReceipt;
		d.head(saved?2:1);
		d.session(Fault::None,[&](Ledger& ledger,Lease&){
			CHECK(ledger.open());
			Mode mode{};
			ElementHandle handle;
			CHECK(ledger.pending(0,mode,handle)==saved);
			if(saved){
				CHECK(mode==Mode::Creating && handle.key==credential());
				Peer peer;
				Applet app(d.source);
				app.retained=&d.objects;
				peer.selected=profile().version;
				peer.session=[&](const Bytes& request){ ++app.transfers; return app.evaluate(request); };
				Bus access(peer);
				CHECK(ledger.evaluate(access,d.control,d.random,[&](auto& chip){
					RegisteredElement<Se050P256<Se050AesSession>,Ledger> driver(chip,ledger);
					Se050Capacity capacity;
					return chip.probe(capacity) && driver.reconcile(handle,permit)==Resolve::Absent;
				}));
			}
			std::uint32_t next;
			CHECK(ledger.nextObject(next) && next==credential().object+saved);
		});
		CHECK(!d.objects.generateCount && !d.objects.deleteCount && !d.objects.signCount);
		d.head(saved?3:1);
	}
}

}
int main(int argc,char** argv){
	CHECK(argc==2);
	std::signal(SIGPIPE,SIG_IGN);
	SecretBuffer<SealedBytes+16> input;
	CHECK(std::cin.read(reinterpret_cast<char*>(input.data()),input.size()) && std::cin.peek()==EOF);
	operations(input.data(),std::string(argv[1])+"-lifecycle");
	lost(input.data(),std::string(argv[1])+"-cut");
	std::cout<<"FIDO / NXP SCP03 / mTLS / SQLite: consent, session renewal, revocation, 6 CAS faults, reconciliation and stale flash PASS\n";
}

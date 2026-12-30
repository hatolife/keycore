#include "element_tls_device.hpp"
#include "credential_peer.hpp"
#include "credential_session.hpp"

namespace {
using Count=AssertionCounter<Channel>;
using CreateBus=Se050T1Element<CredentialPeer>;
using Creator=ApprovedElement<Ledger,CreateBus,Control,Entropy>;
using Authenticate=AssertionAuthority<Driver,Ledger,Count,Sensor>;
struct Fresh {
	unsigned calls=0,fail=0,zero=0;
	bool operator()(Byte* out,std::size_t n){
		CHECK(n==(calls?12u:32u));
		if(++calls==zero){ std::fill_n(out,n,0); return true; }
		return calls!=fail && RAND_bytes(out,static_cast<int>(n))==1;
	}
};
using Make=CredentialAuthority<Creator,Ledger,Count,Sensor,Fresh>;
enum class Loss { None, Full, Token, Nonce, ZeroToken, ZeroNonce, Miss, Storage, Count, Crc, Revoked,
	Clock, Settings, Cancel, Changed, Reentry, Late, BadSignature, AfterSign, Peer, Counter, Lost, NoRoom };
static_assert(unsigned(Loss::NoRoom)==22,"failure coverage");
using Input=SecretBuffer<Message::Size>;
Message receive(Input& request){
	CHECK(std::cin.read(reinterpret_cast<char*>(request.data()),request.size()));
	return {request.data()};
}
template<class T> void output(const T& bytes){
	CHECK(std::cout.write(reinterpret_cast<const char*>(bytes.data()),bytes.size()));
}
struct Run {
	Device base;
	const AnchorScope scope;
	const std::string counterPath;
	Word serial=0,prior;
	ElementHash signedDigest{};
	Run(const Byte* input,std::string path,Word n):base(input,path),scope(countScope<Count>(base.binding)),
			counterPath(path+"-count"),prior(n){
		base.commission();
		manufacture(counterPath,scope);
		connectAnchor(counterPath,Fault::None,scope,[&](Channel& ch,Lease&,const AnchorId& id){
			Count count(base.keys,ch,scope,id);
			CHECK(count.enroll(permit));
			for(Word i=1;i<=prior;++i){
				Word value;
				CHECK(count.next(value) && value==i && count.consume(value,permit) && count.confirmed(value));
			}
		},base.identity);
	}
	template<class Task> void with(Fault fault,Task task){
		base.session(fault,[&](Ledger& ledger,Lease& record){
			CHECK(ledger.open());
			connectAnchor(counterPath,Fault::None,scope,[&](Channel& ch,Lease& revision,const AnchorId& id){
				Count count(base.keys,ch,scope,id);
				CHECK(count.open());
				task(ledger,count,record,revision);
			},base.identity);
		});
	}
	void refusals(Message request){
		with(Fault::None,[&](Ledger& ledger,Count& count,Lease&,Lease&){
			CredentialPeer peer(base.source,base.objects);
			CreateBus bus(peer);
			Creator driver(ledger,bus,base.control,base.random);
			Fresh rng;
			Sensor sensor(scope,request.digest(),++serial,true);
			Make make(driver,ledger,count,sensor,base.keys,rng,hold,localMask);
			CredentialReply reply;
			for(unsigned i=0;i<25;++i){
				sensor=Sensor(scope,request.digest(),++serial,true);
				CredentialVerification proof;
				request.authorize(proof,sensor.op,1);
				switch(i){
				case 0: sensor.op.requireUv=false; proof.operation=sensor.op; break;
				case 1: ++sensor.op.key[2]; break;
				case 2: ++sensor.op.generation; break;
				case 3: ++sensor.op.device[2]; break;
				case 4: ++sensor.op.command[3]; break;
				case 5: ++proof.operation.channel; break;
				case 6: ++proof.permissions; break;
				case 7: ++proof.token.data()[1]; break;
				case 8: sensor.state.settings=true; break;
				case 9: sensor.live=false; break;
				case 10: proof.verified=false; break;
				case 11: sensor.available=false; break;
				}
				const Word ticket=make.begin(request.data(),request.size(),proof);
				CHECK(!vault_data_detail::nonzero(proof.token.data(),32));
				if(i<12){ CHECK(!ticket); continue; }
				CHECK(ticket==serial);
				Word status=1;
				for(unsigned tick=1;tick<=samples && status;++tick){
					sensor.tick(tick);
					if(i==12){ sensor.state.keys=hold.keys; }
					if(i==13){ sensor.state.keys=1u<<17; }
					if(i==14 && tick>=52){ sensor.state.keys=0; }
					if(i==15 && tick>=55){ sensor.state.keys=hold.keys; }
					if(tick==9){
						switch(i){
						case 16: sensor.state.now-=21; break;
						case 17: ++sensor.op.channel; break;
						case 18: sensor.state.now+=101; break;
						case 19: ++sensor.state.usbGeneration; break;
						case 20: sensor.state.settings=true; break;
						case 21: make.cancel(); break;
						case 22: CHECK(!make.poll(serial+1,reply)); break;
						case 23: CHECK(!make.begin(request.data(),request.size(),proof)); break;
						case 24: sensor.state.now+=15000; break;
						}
					}
					reply.bytes.fill(0xff);
					status=make.poll(ticket,reply);
					CHECK(status!=2 && empty(reply));
				}
				CHECK((i<16)==(status==1));
				make.cancel();
				sensor=Sensor(scope,request.digest(),serial,true);
				CredentialVerification replay;
				request.authorize(replay,sensor.op,1);
				CHECK(!make.begin(request.data(),request.size(),replay) && !make.stopped());
			}
			CHECK(!peer.frames && !peer.pulses && !rng.calls && !base.random.calls);
		});
	}
	void create(Message request,Loss loss=Loss::None,bool excluded=false){
		if(loss==Loss::NoRoom){ Db db(base.path); db.exec("UPDATE local SET remaining=2"); }
		with(loss==Loss::Lost?Fault::Lost:Fault::None,[&](Ledger& ledger,Count& count,Lease& record,Lease& revision){
			CredentialPeer peer(base.source,base.objects);
			CreateBus bus(peer);
			Creator driver(ledger,bus,base.control,base.random);
			Fresh rng;
			Sensor sensor(scope,request.digest(),++serial,true);
			Make make(driver,ledger,count,sensor,base.keys,rng,hold,localMask);
			CredentialVerification proof;
			request.authorize(proof,sensor.op,1);
			const Word ticket=make.begin(request.data(),request.size(),proof);
			CHECK(ticket==serial && !vault_data_detail::nonzero(proof.token.data(),32));
			if(loss==Loss::Token){ rng.fail=1; }
			if(loss==Loss::Nonce){ rng.fail=2; }
			if(loss==Loss::ZeroToken){ rng.zero=1; }
			if(loss==Loss::ZeroNonce){ rng.zero=2; }
			if(loss==Loss::Miss){ base.flash.cut=base.flash.operations+1; }
			if(loss==Loss::Storage){ record.active=false; }
			if(loss==Loss::Count){ revision.active=false; }
			if(loss==Loss::Full){ base.objects.fault=Wire::Full; }
			if(loss==Loss::BadSignature){ base.objects.fault=Wire::InvalidSignature; }
			if(loss==Loss::Crc){ peer.error=Peer::Crc; peer.target=10; }
			base.objects.attestation=&signedDigest;
			base.objects.after=[&](unsigned){
				if(base.objects.signCount){
					if(loss==Loss::AfterSign){ record.active=false; }
					if(loss==Loss::Peer){ base.control.enabled=false; }
					if(loss==Loss::Counter){ revision.active=false; }
					if(loss==Loss::Late){ sensor.state.now+=15000; }
				}else if(base.objects.generateCount){
					switch(loss){
					case Loss::Revoked: sensor.live=false; break;
					case Loss::Clock: sensor.state.now+=30000; break;
					case Loss::Settings: sensor.state.settings=true; break;
					case Loss::Cancel: make.cancel(); break;
					case Loss::Changed: ++sensor.state.usbGeneration; break;
					case Loss::Reentry:{
						CredentialReply nested;
						CHECK(!make.poll(ticket,nested) && empty(nested));
						break;
					}
					default: break;
					}
				}
			};
			CredentialReply reply;
			for(unsigned i=1;i<=samples;++i){
				sensor.tick(i);
				reply.bytes.fill(0xff); reply.size=1;
				const Word result=make.poll(ticket,reply);
				if(i<samples){
					CHECK(result==1 && empty(reply) && !peer.frames && !peer.pulses && !rng.calls);
				}else if(loss!=Loss::None){
					CHECK(!result && empty(reply) && make.stopped());
				}else if(excluded){
					CHECK(result==2 && reply.size==1 && reply.bytes[0]==0x19 && !rng.calls && !peer.pulses);
					CHECK(!vault_data_detail::nonzero(reply.bytes.data()+1,reply.bytes.size()-1));
				}else{
					CHECK(result==2 && !make.stopped() && reply.size<=reply.bytes.size() && reply.size>300 && !reply.bytes[0]);
					CHECK(!vault_data_detail::nonzero(reply.bytes.data()+reply.size,reply.bytes.size()-reply.size));
					CHECK(peer.pulses==4 && peer.generation.transfers==10 && peer.attest.transfers==9 && rng.calls==2);
					CHECK(base.objects.generateCount==1 && base.objects.signCount==1 && signedDigest!=ElementHash{});
					std::array<Byte,2> header{{Byte(reply.size),Byte(reply.size>>8)}};
					output(header); output(reply.bytes); output(signedDigest); std::cout.flush();
				}
			}
			CHECK(!make.poll(ticket,reply) && empty(reply) && peer.halted && !peer.ena);
			CHECK(base.objects.generateCount<=1 && base.objects.signCount<=1 && !base.objects.deleteCount);
			if(loss!=Loss::None){
				const bool generation=loss>=Loss::Crc && loss<=Loss::Counter;
				const bool sign=loss>=Loss::Late && loss<=Loss::Counter;
				CHECK(base.objects.generateCount==unsigned(generation) && base.objects.signCount==unsigned(sign));
			}
			base.objects.after={}; base.objects.attestation=nullptr;
		});
	}
	void auth(Message request,bool verified,bool success){
		with(Fault::None,[&](Ledger& ledger,Count& count,Lease&,Lease&){
			Peer peer;
			peer.selected=profile().version;
			Applet app(base.source);
			app.retained=&base.objects;
			peer.session=[&](const Bytes& packet){ ++app.transfers; return app.evaluate(packet); };
			Bus bus(peer);
			Driver driver(ledger,bus,base.control,base.random);
			Sensor sensor(scope,request.digest(),++serial,verified);
			Authenticate auth(driver,ledger,count,sensor,hold,localMask);
			Verification proof;
			request.authorize(proof,sensor.op,2);
			AssertionPacket packet;
			const bool ok=auth.prepare(request.data(),request.size(),verified?&proof:nullptr,packet);
			CHECK(ok==success && !peer.pulses);
			if(!ok){ CHECK(packet==AssertionPacket{}); return; }
			CHECK(packet[67]==5 && packet[71]==prior+1);
			ElementHash hash;
			std::copy_n(packet.begin()+3,32,hash.begin());
			CHECK(ledger.find(hash,base.policy.registered) && base.policy.registered.key.requireUv);
			base.policy.target=base.policy.registered.key;
			CHECK(SHA256(packet.data()+35,69,base.objects.signingDigest.data()));
			const Word ticket=auth.begin(packet);
			CHECK(ticket==serial);
			AssertionReply reply;
			for(unsigned i=1;i<=samples;++i){
				sensor.tick(i);
				const Word result=auth.poll(ticket,reply);
				if(i<samples){ CHECK(result==1 && reply==AssertionReply{} && !peer.frames && !peer.pulses); }
				else{ CHECK(result==2 && reply[0]>=8 && reply[0]<=72); }
			}
			CHECK(peer.halted && !peer.ena && peer.pulses==2);
			output(packet); output(reply);
			++prior;
		});
	}
};
}
int main(int argc,char** argv){
	CHECK(argc==2);
	std::signal(SIGPIPE,SIG_IGN);
	const std::string name=std::string(argv[1])+"-credential-";
	for(unsigned i=0;i<2;++i){
		SecretBuffer<SealedBytes+16> registration;
		CHECK(std::cin.read(reinterpret_cast<char*>(registration.data()),registration.size()));
		Input request;
		const Message original=receive(request);
		Run run(registration.data(),name+std::to_string(i),i*3);
		run.refusals(original);
		run.create(original);
		Input exclude,plain,other,altered,verified;
		run.create(receive(exclude),Loss::None,true);
		run.auth(receive(plain),false,false);
		run.auth(receive(other),true,false);
		run.auth(receive(altered),true,false);
		run.auth(receive(verified),true,true);
		CHECK(run.base.objects.signCount==2 && run.base.run(Op::Delete)==R::Deleted);
		run.auth({verified.data()},true,false);
		run.base.head(5);
		std::cout.flush();
		if(!i){
			for(unsigned n=1;n<=unsigned(Loss::NoRoom);++n){
				Run fault(registration.data(),name+"loss-"+std::to_string(n),0);
				fault.create(original,Loss(n));
				if(Loss(n)==Loss::Lost){
					fault.base.head(2);
					fault.base.session(Fault::None,[&](Ledger& ledger,Lease&){
						ElementState mode;
						ElementHandle h;
						CHECK(ledger.open() && ledger.pending(0,mode,h) && mode==ElementState::Creating && h.key.requireUv);
						CHECK(ledger.plan(h.key.rp,&h.key.credential,1,h.key.identity,h.key.object)==ElementPlan::Blocked);
					});
				}
			}
		}
	}
	CHECK(std::cin.peek()==EOF);
}

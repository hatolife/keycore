#include "element_tls_device.hpp"
#include "assertion_session.hpp"

namespace {
using Count=AssertionCounter<Channel>;
struct Observer:Sensor {
	using Sensor::Sensor;
	std::function<void()> interrupt;
	bool current(const AssertionOperation& check) const{
		if(interrupt){ interrupt(); }
		return Sensor::current(check);
	}
};
using Secure=AssertionAuthority<Driver,Ledger,Count,Observer>;
enum class Loss { None, Ledger, Counter, Chip, Guard, Usb, Reenter, Timeout, BadSignature };
// 使い捨ての公開点と署名結果だけを検証側のパイプへ返す。
template<class T> void publish(const T& value){
	CHECK(std::cout.write(reinterpret_cast<const char*>(value.data()),value.size()));
}
struct Evaluation {
	Device base;
	const Requests req;
	const AnchorScope scope;
	const std::string storage;
	Word serial=0,next=1;
	Evaluation(const Byte* input,std::string path):base(input,path),req{input+SealedBytes+16},
		scope(countScope<Count>(base.binding)),storage(path+"-count"){
		base.policy.target=req.key();
		base.commission();
		CHECK(base.run(Op::Generate)==R::Created && base.policy.registered.key==req.key());
		publish(base.policy.registered.point);
		manufacture(storage,scope);
		connectAnchor(storage,Fault::None,scope,[&](Channel& ch,Lease&,const AnchorId& id){
			Count count(base.keys,ch,scope,id);
			CHECK(count.enroll(permit));
		},base.identity);
	}
	template<class Task> void with(Fault failure,Task task){
		base.session(Fault::None,[&](Ledger& ledger,Lease& record){
			CHECK(ledger.open());
			connectAnchor(storage,failure,scope,[&](Channel& ch,Lease& revision,const AnchorId& id){
				Count count(base.keys,ch,scope,id);
				CHECK(count.open());
				Peer peer;
				peer.selected=profile().version;
				Applet app(base.source);
				app.retained=&base.objects;
				peer.session=[&](const Bytes& request){ ++app.transfers; return app.evaluate(request); };
				Bus bus(peer);
				Driver driver(ledger,bus,base.control,base.random);
				Observer sensor(base.binding,req,++serial,true);
				Secure authorizer(driver,ledger,count,sensor,hold,localMask);
				task(authorizer,sensor,peer,record,revision);
				CHECK(peer.halted && !peer.ena);
			},base.identity);
		});
	}
	void renew(Observer& sensor,bool proof){
		sensor=Observer(base.binding,req,++serial,proof);
	}
	bool submit(Secure& a,Observer& m,AssertionPacket& p,bool proof=true){
		Verification v;
		req.verify(v,m.op);
		const bool result=a.prepare(req.packet(proof),req.length(proof),proof?&v:nullptr,p);
		if(proof){ CHECK(std::all_of(v.token.data(),v.token.data()+32,[](Byte n){ return !n; })); }
		CHECK(p==(result?req.expected(proof,next):AssertionPacket{}));
		return result;
	}
	void altered(){
		with(Fault::None,[&](Secure& a,Observer& m,Peer& peer,Lease&,Lease&){
			AssertionPacket packet;
			AssertionReply reply;
			for(unsigned i=0;i<packet.size();++i){
				renew(m,true);
				CHECK(submit(a,m,packet));
				packet[i]^=1;
				CHECK(!a.begin(packet) && !a.begin(req.expected(true,next)));
				CHECK(!a.poll(serial,reply) && reply==AssertionReply{} && !peer.frames && !peer.pulses);
			}
			// 準備済みの同一番号は、権限側を作り直さず取り消しても再発行できない。
			renew(m,true);
			CHECK(submit(a,m,packet)); a.cancel(); m.available=true;
			CHECK(!submit(a,m,packet));
			for(unsigned i=0;i<18;++i){
				const bool proof=i>=6;
				renew(m,proof);
				Bytes raw(req.packet(proof),req.packet(proof)+req.length(proof));
				switch(i){
				case 0: raw[4]='v'; break;
				case 1: raw[64]^=1; break;
				case 2: m.op.requireUv=true; break;
				case 3: ++m.op.generation; break;
				case 4: ++m.op.key[0]; break;
				case 5: ++m.op.device[0]; break;
				case 6: raw[24]^=1; break;
				case 7: raw[120]^=1; break;
				case 8: ++m.op.channel; break;
				case 10: ++m.op.usb; break;
				case 11: ++m.op.command[0]; break;
				case 12: m.state.settings=true; break;
				case 13: m.state.trusted=false; break;
				case 14: m.live=false; break;
				case 15: m.available=false; break;
				case 16: m.state.now+=30000; break;
				case 17: m.interrupt=[&](){ a.cancel(); }; break;
				}
				if(i<8){ CHECK(SHA256(raw.data(),raw.size(),m.op.command.data())); }
				Verification v;
				req.verify(v,m.op);
				if(i==8){ --v.operation.channel; }
				if(i==9){ --v.operation.serial; }
				CHECK(!a.prepare(raw.data(),raw.size(),proof?&v:nullptr,packet));
				CHECK(packet==AssertionPacket{} && !a.stopped() && !peer.frames && !peer.pulses);
			}
		});
	}
	void presence(){
		with(Fault::None,[&](Secure& a,Observer& m,Peer& peer,Lease&,Lease&){
			for(unsigned k=0;k<20;++k){
				renew(m,true);
				AssertionPacket packet;
				CHECK(submit(a,m,packet));
				const auto id=a.begin(packet);
				CHECK(id==serial && id);
				AssertionReply reply;
				Word status=1;
				for(unsigned i=1;i<=samples && status;++i){
					m.tick(i);
					if(k==0){ m.state.keys=hold.keys; }
					if(k==1){ m.state.keys=m.state.keys?1u<<17:0; }
					if(k==2 && i>=52){ m.state.keys=0; }
					if(k==3 && i>=55){ m.state.keys=hold.keys; }
					if(i==28){
						switch(k){
						case 4: ++m.state.usbGeneration; break;
						case 5: ++m.op.serial; break;
						case 6: ++m.op.channel; break;
						case 7: m.live=false; break;
						case 8: m.state.settings=true; break;
						case 9: m.state.trusted=false; break;
						case 10: m.state.now+=101; break;
						case 11: m.state.now-=21; break;
						case 12: m.state.now+=15000; break;
						case 13: a.cancel(); break;
						case 14: CHECK(!a.begin(packet)); break;
						case 15: CHECK(!a.poll(id+1,reply)); break;
						case 16: m.interrupt=[&](){ CHECK(!a.begin(packet)); }; break;
						case 17: m.interrupt=[&](){ CHECK(!a.poll(id,reply)); }; break;
						case 18: m.interrupt=[&](){ a.cancel(); }; break;
						case 19: CHECK(!submit(a,m,packet)); break;
						}
					}
					reply.fill(0xff);
					status=a.poll(id,reply);
					CHECK(status<2 && reply==AssertionReply{} && !peer.pulses && !peer.frames);
				}
				CHECK((k<4)==(status==1));
				a.cancel(); CHECK(!a.poll(id,reply) && !a.stopped());
			}
		});
	}
	void sign(bool proof,Loss stop=Loss::None,Fault loss=Fault::None){
		with(loss,[&](Secure& a,Observer& m,Peer& peer,Lease& record,Lease& revision){
			renew(m,proof);
			AssertionPacket packet;
			CHECK(submit(a,m,packet,proof));
			const Word id=a.begin(packet);
			CHECK(id==serial);
			const auto before=base.objects.signCount;
			const auto data=req.expected(proof,next);
			CHECK(SHA256(data.data()+35,69,base.objects.signingDigest.data()));
			base.objects.fault=stop==Loss::BadSignature?Wire::InvalidSignature:Wire::None;
			base.objects.after=[&](unsigned){
				if(base.objects.signCount==before){ return; }
				switch(stop){
				case Loss::Ledger: record.active=false; break;
				case Loss::Counter: revision.active=false; break;
				case Loss::Chip: base.control.enabled=false; break;
				case Loss::Guard: m.live=false; break;
				case Loss::Usb: ++m.state.usbGeneration; break;
				case Loss::Timeout: m.state.now+=15000; break;
				case Loss::Reenter:{
					AssertionReply nested;
					CHECK(!a.poll(id,nested) && nested==AssertionReply{});
					break;
				}
				default: break;
				}
			};
			packet.fill(255);
			AssertionReply reply;
			const bool ok=stop==Loss::None && loss==Fault::None;
			for(unsigned i=1;i<=samples;++i){
				m.tick(i);
				reply.fill(255);
				auto status=a.poll(id,reply);
				if(i<samples){
					CHECK(status==1 && reply==AssertionReply{} && !peer.frames && !peer.pulses);
				}else if(ok){
					CHECK(status==2 && reply[0]>=8 && reply[0]<=72);
					publish(data); publish(reply);
				}else{ CHECK(!status && reply==AssertionReply{} && a.stopped()); }
			}
			if(loss==Fault::None){
				CHECK(peer.pulses==2 && base.objects.signCount==before+1);
			}else{ CHECK(!peer.pulses && !peer.frames && base.objects.signCount==before); }
			if(loss==Fault::None || loss==Fault::Lost || loss==Fault::ChangedReceipt){ ++next; }
			CHECK(!a.poll(id,reply) && reply==AssertionReply{} && !a.begin(data));
			base.objects.after={}; base.control.enabled=true; base.objects.fault=Wire::None;
		});
	}
};
}
int main(int argc,char** argv){
	CHECK(argc==2);
	std::signal(SIGPIPE,SIG_IGN);
	SecretBuffer<SealedBytes+16+Requests::Size> input;
	CHECK(std::cin.read(reinterpret_cast<char*>(input.data()),input.size()) && std::cin.peek()==EOF);
	Evaluation test(input.data(),std::string(argv[1])+"-assert");
	test.altered();
	test.presence();
	test.sign(false); test.sign(true);
	for(auto loss:{Fault::Lost,Fault::ChangedReceipt,Fault::Short,Fault::WrongChallenge,Fault::WrongPermit,Fault::ServerRevoked}){
		test.sign(true,Loss::None,loss);
	}
	for(auto stop:{Loss::Ledger,Loss::Counter,Loss::Chip,Loss::Guard,Loss::Usb,Loss::Reenter,Loss::Timeout,Loss::BadSignature}){
		test.sign(true,stop);
	}
	test.sign(true);
	CHECK(test.next==14 && test.base.objects.signCount==11 && test.base.objects.generateCount==1 && !test.base.objects.deleteCount);
	test.base.head(3);
}

#pragma once
#include "assertion_gateway.hpp"
#include "assertion_verification.hpp"

namespace keycore { namespace rp2350 {
// 0129。Secure側だけが所有する1件の受信記録、署名回数、承認と署名の結合。
// Monitorは受信記録を一度だけ発行し、USB・期限・走査と権限の失効を独立に監視する。
template<class Driver,class Registry,class Counter,class Monitor> class AssertionAuthority {
	using Word=std::uint32_t;
	using Byte=std::uint8_t;
	struct Policy {
		Monitor& monitor;
		Counter& counter;
		AssertionOperation op{};
		ElementRequest expected{};
		Word count=0,elapsed=0,issued=0,duration=0;
		bool revoked=false,attempted=false,confirmed=false;

		void reset(){
			op={}; expected={};
			count=elapsed=issued=duration=0;
			revoked=attempted=confirmed=false;
		}
		ElementInput input(){
			auto sample=monitor.input();
			const Word age=sample.now-op.start;
			if(!sample.trusted || sample.settings || sample.usbGeneration!=op.usb || age>=30000 || age<elapsed ||
				(expected.userVerified && sample.now-issued>=duration) || !monitor.current(op)){ revoked=true; }
			elapsed=age;
			if(revoked){ sample.trusted=false; }
			return sample;
		}
		bool allows(const ElementRequest& r) const{
			return !revoked && count && r.operation==ElementOperation::Assert && r.handle==expected.handle &&
				r.digest==expected.digest && r.userVerified==expected.userVerified && r.usbGeneration==op.usb;
		}
		template<class Check,class Sign> bool assertion(const ElementRequest& r,Check check,Sign sign){
			if(attempted || !allows(r)){ return false; }
			attempted=true;
			confirmed=counter.consume(count,check) && check() && sign() && check() &&
				counter.confirmed(count) && check();
			return confirmed;
		}
	};
	using Service=FidoElement<Driver,Policy>;
	Registry& registry_;
	Policy policy_;
	Service service_;
	AssertionGateway<Service,Registry> gateway_;
	enum class Mode { Idle, Ready, Active, Stopped };
	Mode mode_=Mode::Idle;
	Word last_=0,ticket_=0;
	bool busy_=false;
	struct Lock {
		bool& flag;
		explicit Lock(bool& f):flag(f){ flag=true; }
		~Lock(){ flag=false; }
	};
	void finish(){
		gateway_.cancel();
		policy_.counter.cancel();
		policy_.reset();
		ticket_=0;
		mode_=service_.stopped() || policy_.counter.stopped()?Mode::Stopped:Mode::Idle;
	}
	bool claim(const Byte* raw,std::size_t size,AssertionVerification* proof,AssertionPacket& packet){
		auto& op=policy_.op;
		if(!policy_.monitor.claim(op) || policy_.revoked || !op.valid() || op.serial<=last_){ return false; }
		last_=op.serial;
		const auto sample=policy_.input();
		if(!sample.trusted || !registry_.boundTo(op.device,op.key,op.generation) ||
			!policy_.counter.boundTo(op.device,op.key,op.generation)){ return false; }
		AssertionCommand command;
		if(!command.parse(raw,size) || !op.received(command) || command.withProof()!=(proof!=nullptr) ||
			(!proof && op.requireUv)){ return false; }
		auto& wanted=policy_.expected;
		if(proof){
			if(!proof->take(command,op,sample.now)){ return false; }
			policy_.issued=proof->issued; policy_.duration=proof->duration;
			wanted.userVerified=true;
		}
		wanted.operation=ElementOperation::Assert;
		wanted.usbGeneration=op.usb;
		if(!policy_.input().trusted || !registry_.find(command.credential(),wanted.handle) ||
			(wanted.handle.key.requireUv && !proof) || !wanted.handle.key.valid() ||
			wanted.handle.point[0]!=4 || wanted.handle.key.identity.board!=op.device ||
			wanted.handle.key.rp!=command.rp() || wanted.handle.key.credential!=command.credential() ||
			!policy_.input().trusted || !policy_.counter.next(policy_.count) || !policy_.count){ return false; }
		packet={{1,1,0}};
		std::copy(command.credential().begin(),command.credential().end(),packet.begin()+3);
		std::copy(command.rp().begin(),command.rp().end(),packet.begin()+35);
		packet[67]=wanted.userVerified?5:1;
		for(unsigned i=0;i<4;++i){ packet[71-i]=static_cast<Byte>(policy_.count>>(8*i)); }
		std::copy(command.client().begin(),command.client().end(),packet.begin()+72);
		return !mbedtls_sha256(packet.data()+35,69,wanted.digest.data(),0) && policy_.input().trusted;
	}
public:
	AssertionAuthority(Driver& driver,Registry& registry,Counter& counter,Monitor& monitor,
			PresencePolicy gesture,std::uint64_t localKeys)
		:registry_(registry),policy_{monitor,counter},service_(driver,policy_,gesture,localKeys),gateway_(service_,registry){}
	AssertionAuthority(const AssertionAuthority&)=delete;
	AssertionAuthority& operator=(const AssertionAuthority&)=delete;
	~AssertionAuthority(){ cancel(); }
	bool stopped() const{ return mode_==Mode::Stopped; }
	// 保護側の受信完了時にだけ実行する。出力は公開可能な照合用の提案で、署名権限を付与しない。
	bool prepare(const Byte* raw,std::size_t size,AssertionVerification* proof,AssertionPacket& packet){
		packet={};
		if(busy_ || mode_!=Mode::Idle){
			if(proof){ proof->discard(); }
			cancel(); return false;
		}
		Lock lock(busy_);
		const bool accepted=claim(raw,size,proof,packet);
		if(proof){ proof->discard(); }
		if(!accepted || policy_.revoked){ finish(); packet={}; return false; }
		mode_=Mode::Ready;
		return true;
	}
	// NSからは既存の104 Bと受付番号だけを受け取る。不一致なら準備済みの操作も失効する。
	Word begin(const AssertionPacket& packet){
		if(busy_ || mode_!=Mode::Ready){ cancel(); return 0; }
		Lock lock(busy_);
		if(!policy_.input().trusted || !(ticket_=gateway_.begin(packet)) || policy_.revoked){
			finish(); return 0;
		}
		mode_=Mode::Active;
		return policy_.op.serial;
	}
	Word poll(Word serial,AssertionReply& reply){
		reply={};
		if(busy_ || mode_!=Mode::Active || serial!=policy_.op.serial){ cancel(); return 0; }
		Lock lock(busy_);
		AssertionReply result{};
		const auto status=gateway_.poll(ticket_,result);
		if(status==1 && !policy_.revoked){ return 1; }
		const bool release=status==2 && policy_.confirmed && policy_.input().trusted;
		finish();
		if(!release){ return 0; }
		reply=result;
		return 2;
	}
	// 切断や取消は待機中・確定中・チップ通信中のいずれでも出力を取り消す。
	void cancel(){
		if(busy_){ policy_.revoked=true; gateway_.cancel(); return; }
		if(mode_==Mode::Ready || mode_==Mode::Active){ finish(); }
	}
};
}}

#pragma once
#include "../../auth/element/approved_element.hpp"
#include "../../auth/element/credential_response.hpp"
#include "credential_id.hpp"

namespace keycore { namespace rp2350 {
// 0132。Secure側で受け付けた登録要求を、1回の本人確認・物理承認に拘束する。
// 生成と自己署名は別々の保護接続で各1回。汎用の鍵選択・署名・再送を提供しない。
template<class Driver,class Registry,class Counter,class Monitor,class Random> class CredentialAuthority {
	using Word=std::uint32_t;
	using Byte=std::uint8_t;
	Driver& driver_;
	Registry& registry_;
	Counter& counter_;
	Monitor& monitor_;
	Random& random_;
	DeviceKeys::CredentialIssuer issuer_;
	const PresencePolicy gesture_;
	const std::uint64_t local_;
	PhysicalPresence presence_;
	CtapOperation op_{};
	CredentialCommand command_;
	CredentialId id_{};
	CredentialResponse response_;
	CredentialReply result_{};
	enum class Mode { Idle, Waiting, Stopped };
	Mode mode_=Mode::Idle;
	Word last_=0,elapsed_=0,issued_=0,duration_=0;
	bool busy_=false,revoked_=false;

	struct Lock {
		bool& flag;
		explicit Lock(bool& f):flag(f){ flag=true; }
		~Lock(){ flag=false; }
	};
	void finish(bool stop=false){
		presence_.cancel();
		command_.clear(); response_.clear();
		mbedtls_platform_zeroize(id_.data(),id_.size());
		mbedtls_platform_zeroize(result_.bytes.data(),result_.bytes.size());
		result_.size=0; op_={}; elapsed_=issued_=duration_=0;
		revoked_=false; mode_=stop?Mode::Stopped:Mode::Idle;
	}
	ElementInput input(){
		auto s=monitor_.input();
		const Word age=s.now-op_.start;
		if(!s.trusted || s.settings || s.usbGeneration!=op_.usb || age>=30000 || age<elapsed_ ||
			(duration_ && s.now-issued_>=duration_) || !monitor_.current(op_)){ revoked_=true; }
		elapsed_=age;
		if(revoked_){ s.trusted=false; }
		return s;
	}
	bool bound() const{
		return issuer_.bound(op_) && registry_.boundTo(op_.device,op_.key,op_.generation) &&
			counter_.boundTo(op_.device,op_.key,op_.generation);
	}
	bool claim(const Byte* raw,std::size_t n,CredentialVerification& proof){
		if(!monitor_.claim(op_) || revoked_ || !op_.valid() || !op_.requireUv || op_.serial<=last_){ return false; }
		last_=op_.serial;
		const auto sample=input();
		if(!sample.trusted || !bound() || !command_.parse(raw,n) || !proof.take(command_,op_,sample.now)){ return false; }
		issued_=proof.issued; duration_=proof.duration;
		const auto now=input();
		return now.trusted && gesture_.mode==PresenceMode::Hold && gesture_.holdMs>=1000 &&
			presence_.begin(gesture_,local_,false,false,now.now,30000-elapsed_,op_.usb,now.settings);
	}
	struct Permit {
		CredentialAuthority& owner;
		bool& taken;
		bool valid() const{ return owner.input().trusted; }
		bool operator()() const{
			if(taken){ owner.revoked_=true; return false; }
			taken=valid(); return taken;
		}
	};
	bool execute(){
		ElementHandle h{};
		auto& key=h.key;
		key.rp=command_.rp();
		key.purpose=ElementPurpose::FidoEs256; key.generation=op_.generation; key.requireUv=true;
		if(!input().trusted || !bound()){ return false; }
		const auto plan=registry_.plan(key.rp,command_.exclusions(),command_.excluded(),key.identity,key.object);
		if(!input().trusted || !bound()){ return false; }
		if(plan==ElementPlan::Excluded){
			result_.bytes[0]=0x19; result_.size=1;
			return true;
		}
		Word count=0,observed=0;
		if(plan!=ElementPlan::Available || !counter_.snapshot(count) || !input().trusted ||
			!issuer_.issue(op_,command_,key,random_,id_) || !input().trusted || !key.valid()){ return false; }
		bool generated=false,signedOnce=false;
		if(!driver_.generate(key,Permit{*this,generated},h.point) || !generated || !input().trusted){ return false; }
		ElementHash digest{};
		ElementSignature signature;
		ElementHandle found;
		return bound() && response_.prepare(command_,h,id_,count,digest) && input().trusted &&
			driver_.sign(h,digest,Permit{*this,signedOnce},signature) && signedOnce && input().trusted &&
			registry_.find(key.credential,found) && found==h && input().trusted &&
			counter_.snapshot(observed) && observed==count && bound() && input().trusted &&
			response_.pack(signature,result_);
	}
public:
	CredentialAuthority(Driver& driver,Registry& registry,Counter& counter,Monitor& monitor,DeviceKeys& keys,
			Random& rng,PresencePolicy gesture,std::uint64_t local)
		:driver_(driver),registry_(registry),counter_(counter),monitor_(monitor),random_(rng),
		issuer_(keys),gesture_(gesture),local_(local){}
	CredentialAuthority(const CredentialAuthority&)=delete;
	CredentialAuthority& operator=(const CredentialAuthority&)=delete;
	~CredentialAuthority(){ finish(); }
	bool stopped() const{ return mode_==Mode::Stopped; }
	// 保護側の受信処理からだけ呼ぶ。利用者IDや証明を通常側の引数から取り込まない。
	Word begin(const Byte* raw,std::size_t n,CredentialVerification& proof){
		if(busy_ || mode_!=Mode::Idle){ proof.discard(); cancel(); return 0; }
		Lock lock(busy_);
		const bool ok=claim(raw,n,proof);
		proof.discard();
		if(!ok || revoked_){ finish(); return 0; }
		mode_=Mode::Waiting; return op_.serial;
	}
	// 0は拒否、1は待機、2は確定応答（成功または除外）。未確定時は出力しない。
	Word poll(Word serial,CredentialReply& out){
		out={};
		if(busy_ || mode_!=Mode::Waiting || serial!=op_.serial){ cancel(); return 0; }
		Lock lock(busy_);
		const auto s=input();
		presence_.sample(s.keys,false,false,s.now,s.usbGeneration,s.trusted,s.settings);
		if(presence_.event()==PresenceEvent::Waiting){ return 1; }
		if(!s.trusted || !presence_.take(s.now,s.usbGeneration,s.settings)){ finish(); return 0; }
		const bool release=execute() && input().trusted && bound();
		if(release){ out=result_; }
		finish(!release);
		return release?2:0;
	}
	void cancel(){
		if(busy_){ revoked_=true; return; }
		if(mode_==Mode::Waiting){ finish(); }
	}
};
}}

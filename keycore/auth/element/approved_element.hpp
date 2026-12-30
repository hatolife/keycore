#pragma once
#include "registered_element.hpp"
#include <type_traits>

namespace keycore {
namespace rp2350 { template<class,class,class,class,class> class CredentialAuthority; }
// 0122。承認の待機中は認証セッションを保持せず、1操作だけを新しい接続に渡す。
// 出力は通信終了・台帳の最終照合と権限の再確認まで呼出し側へ返さない。
template<class Registry,class Bus,class Monitor,class Random> class ApprovedElement {
	template<class,class> friend class FidoElement;
	template<class,class,class,class,class> friend class rp2350::CredentialAuthority;
	Registry& registry_;
	Bus& bus_;
	Monitor& monitor_;
	Random& random_;
	bool busy_=false;
	struct Exclusive {
		ApprovedElement& owner;
		~Exclusive(){ owner.busy_=false; }
	};
	template<class Permission> struct Gate {
		Monitor& monitor;
		Permission permission;
		template<class Registration> bool current(const Registration& r){
			return permission.valid() && monitor.current(r) && permission.valid();
		}
	};
	template<class Permission,class Action> bool perform(Permission permit,Action act){
		if(busy_){ return false; }
		busy_=true;
		Exclusive release{*this};
		Gate<Permission> gate{monitor_,permit};
		auto visit=[&](auto& channel){
			Se050Capacity capacity;
			if(!channel.probe(capacity) || !permit.valid()){ return false; }
			using Driver=typename std::remove_reference<decltype(channel)>::type;
			RegisteredElement<Driver,Registry> registered(channel,registry_);
			return act(registered);
		};
		return permit.valid() && registry_.evaluate(bus_,gate,random_,visit) && permit.valid();
	}
	template<class Permission> bool generate(const ElementKey& key,Permission permit,ElementPoint& point){
		point={};
		ElementPoint result{};
		if(!perform(permit,[&](auto& driver){ return driver.generate(key,permit,result); })){ return false; }
		point=result; return true;
	}
	template<class Permission> bool sign(const ElementHandle& h,const ElementHash& digest,
			Permission permit,ElementSignature& signature){
		signature={};
		ElementSignature result;
		if(!perform(permit,[&](auto& driver){ return driver.sign(h,digest,permit,result); })){ return false; }
		signature=result; return true;
	}
	template<class Permission> bool erase(const ElementHandle& h,Permission permit){
		return perform(permit,[&](auto& driver){ return driver.erase(h,permit); });
	}
public:
	ApprovedElement(Registry& registry,Bus& bus,Monitor& monitor,Random& random)
		:registry_(registry),bus_(bus),monitor_(monitor),random_(random){}
	ApprovedElement(const ApprovedElement&)=delete;
	ApprovedElement& operator=(const ApprovedElement&)=delete;
};
}

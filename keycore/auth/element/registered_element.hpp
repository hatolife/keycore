#pragma once
#include "element_registry.hpp"
#include "se050.hpp"

namespace keycore {
// 0122。承認を得た要求だけを台帳と照合し、永続する副作用の前後を別々に確定する。
// ドライバ、登録台帳、承認元を同じ保護側の単一タスクが排他所有する。
template<class Driver,class Registry> class RegisteredElement {
	template<class,class> friend class FidoElement;
	template<class,class,class,class> friend class ApprovedElement;
	using Lock=typename Registry::Lock;
	using Mode=ElementState;
	Driver& driver_;
	Registry& registry_;

	template<class Permission> bool generate(const ElementKey& key,Permission permit,ElementPoint& out){
		out={};
		if(registry_.busy_ || !registry_.steady()){ return false; }
		Lock lock(registry_.busy_);
		auto check=[&](){ return permit.valid(); };
		if(!check() || driver_.full_ || !driver_.allowed(key) || !registry_.reserve(key,check)){ return false; }
		auto execute=[&](){ return registry_.current() && registry_.anchor_.hasCommitCapacity() && permit(); };
		ElementHandle created{key,{}};
		if(!driver_.generate(key,execute,created.point) || !check() ||
			!registry_.change({key,{}},Mode::Creating,created,Mode::Active,check)){ return false; }
		out=created.point;
		return true;
	}
	template<class Permission> bool sign(const ElementHandle& h,const ElementHash& digest,
			Permission permit,ElementSignature& out){
		out={};
		if(registry_.busy_ || !registry_.steady()){ return false; }
		Lock lock(registry_.busy_);
		ElementSignature candidate;
		auto execute=[&](){ return registry_.current() && permit(); };
		if(!registry_.current() || !registry_.exact(h,Mode::Active) ||
			!driver_.sign(h,digest,execute,candidate) || !registry_.current() || !permit.valid()){ return false; }
		out=candidate;
		return true;
	}
	template<class Permission> bool erase(const ElementHandle& h,Permission permit){
		if(registry_.busy_ || !registry_.steady()){ return false; }
		Lock lock(registry_.busy_);
		auto check=[&](){ return permit.valid(); };
		if(!check() || !driver_.allowed(h.key) || !registry_.current()){ return false; }
		// 未確定の削除を再度行うには、同じ鍵を対象に新しく物理承認を取得する必要がある。
		if(!registry_.exact(h,Mode::Deleting) && !registry_.change(h,Mode::Active,h,Mode::Deleting,check)){ return false; }
		auto execute=[&](){ return registry_.current() && registry_.anchor_.hasCommitCapacity() && permit(); };
		return driver_.erase(h,execute) && check() && registry_.change(h,Mode::Deleting,{},Mode::Empty,check);
	}
public:
	RegisteredElement(Driver& driver,Registry& registry):driver_(driver),registry_(registry){}
	RegisteredElement(const RegisteredElement&)=delete;
	RegisteredElement& operator=(const RegisteredElement&)=delete;
	// 新規の認証済み接続から未確定の対象だけを照合する。ここでは鍵を生成・署名・削除しない。
	template<class Guard> ElementRecovery reconcile(const ElementHandle& h,Guard check){
		using Result=ElementRecovery;
		if(registry_.busy_ || !registry_.steady()){ return Result::Blocked; }
		Lock lock(registry_.busy_);
		if(!check() || !registry_.current()){ return Result::Blocked; }
		const bool creating=registry_.exact(h,Mode::Creating);
		if(!creating && !registry_.exact(h,Mode::Deleting)){ return Result::Blocked; }
		bool present=false;
		if(!driver_.allowed(h.key) || !driver_.exists(h.key.object,present) || !check() ||
			!registry_.current()){ return Result::Blocked; }
		if(!present){
			return registry_.change(h,creating?Mode::Creating:Mode::Deleting,{},Mode::Empty,check)?
				Result::Absent:Result::Blocked;
		}
		if(creating){ return Result::Orphaned; }
		ElementEs256Verifier verifier;
		return driver_.matches(h,verifier) && registry_.current() && check()?Result::NeedsApproval:Result::Blocked;
	}
};
}

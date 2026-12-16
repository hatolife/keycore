#pragma once
#include "manager_lwip_identity_service.hpp"
#include "manager_tls_identity_store.hpp"

namespace keycore {
// 保護Storeで復元した個体鍵を、同一のHTTPSサービスとTLSインスタンスに接続する。
// Provisioningは独立経路で照合済みの現用登録記録・保護鍵の使用許可と、
// TLSが用いるUTCを独立に検証した有効な時刻世代（未成立・失効は0）を供給する。
// 単一NO_SYS文脈で使用し、確認・終了コールバックは再入しない。
template<class Store,class Provisioning> class ManagerLwipStoredIdentity {
	Store& store_;
	Provisioning& provision_;
	ManagerTlsIdentityCandidate candidate_;
	ManagerTlsIdentityGate gate_;
	mbedtls_f_rng_t* const rng_;
	void* const context_;
	ManagerLwipIdentityService service_;
	ManagerTlsMbedTls tls_;
	ManagerTlsRegistration active_{};
	mutable bool lost_=false;
	std::uint32_t time_=0;
	bool timely() const{ return time_ && provision_.timeGeneration()==time_; }
	bool allowed() const{ return timely() && provision_.storedIdentityAllowed() && timely(); }
	bool currentCertificate() const{ return ManagerTlsMbedTls::certificateCurrent(candidate_.publicCertificate()) && timely(); }
	bool confirmed(const ManagerTlsRegistration& record) const{ return provision_.currentRegistration(record); }
	bool valid(const ManagerTlsRegistration& record) const{ return allowed() && confirmed(record) && allowed(); }
	void clearIdentity(){ gate_.revoke(); tls_.close(); candidate_.clear(); active_={}; time_=0; lost_=false; }
public:
	ManagerLwipStoredIdentity(Store& store,Provisioning& provision,std::uint64_t device,mbedtls_f_rng_t* rng,void* context)
		:store_(store),provision_(provision),candidate_(device),gate_(device),rng_(rng),context_(context),service_(gate_,rng,context){}
	ManagerLwipStoredIdentity(const ManagerLwipStoredIdentity&)=delete;
	ManagerLwipStoredIdentity& operator=(const ManagerLwipStoredIdentity&)=delete;
	// TLSとTCPの所有者はこのオブジェクトより先に破棄する。
	~ManagerLwipStoredIdentity(){ clearIdentity(); }
	ManagerTlsMbedTls& tls(){ return tls_; }
	std::uint32_t trustGeneration() const{
		if(lost_ || !active_.revision || !service_.trustGeneration()){ return 0; }
		if(!valid(active_) || !currentCertificate()){ lost_=true; return 0; }
		return service_.trustGeneration();
	}
	// 待受開始前にだけ呼ぶ。同一稼働中に失効した登録世代は再利用しない。
	bool restore(const ManagerTlsRegistration& record,const SecretBuffer<32>& protection){
		if(active_.revision || !rng_ || !ManagerTlsMbedTls::verificationUtc()){ return false; }
		time_=provision_.timeGeneration();
		if(!valid(record)){ time_=0; return false; }
		auto confirm=[&](const auto& r){ return confirmed(r); };
		auto guard=[&](){ return allowed(); };
		if(!store_.restore(candidate_,record,protection,confirm,guard,rng_,context_) ||
			!valid(record) || !currentCertificate() || !candidate_.activate(gate_,record,true,rng_,context_) || !valid(record) || !currentCertificate()){
			clearIdentity(); return false;
		}
		active_=record; return true;
	}
	// ManagerLwipPageServiceのTrustインターフェース。所有していないTLSには鍵を貸さない。
	template<class Bio> bool startTls(ManagerTlsMbedTls& tls,Bio& bio,std::uint32_t generation){
		if(&tls!=&tls_ || !generation || generation!=trustGeneration()){ return false; }
		if(!service_.startTls(tls,bio,generation)){ return false; }
		if(generation!=trustGeneration()){ tls_.close(); return false; }
		return true;
	}
	// 先に世代を失効させ、論理チャネル・TCP・TLSの終了を通してから証明書と鍵を解放する。
	template<class StopTransport> void revoke(StopTransport stopTransport){
		gate_.revoke(); lost_=true;
		stopTransport(); clearIdentity();
	}
	// ボードのNO_SYS周期から通信処理より先に呼ぶ。失効後の秘密鍵を候補に保持し続けない。
	template<class StopTransport> bool pollTrust(StopTransport stopTransport){
		if(trustGeneration()){ return true; }
		if(active_.revision){ revoke(stopTransport); }
		return false;
	}
};
}

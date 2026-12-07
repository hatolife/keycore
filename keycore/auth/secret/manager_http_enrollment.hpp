#pragma once
#include "manager_enrollment.hpp"
#include <keycore/manager_http_router.hpp>
#include <keycore/manager_write_coordinator.hpp>
namespace keycore {
// 初回登録専用HTTPルート。検証済み個体信頼・論理チャネル・乱数・Flash許可は信頼済みPortが供給する。
// Port::connectedはTCP要求を跨ぐ論理チャネルの生存を検査する。writeReady/writePermittedは外側core0書込み区間用とする。
// Storeは初期状態を独立した信頼根拠で検証する。未登録状態の推定やHTTP本文からの物理許可は認めない。
template<class Enrollment,class Store,class Port> class ManagerHttpEnrollment {
	using S=ManagerHttpStatus;
	enum class Stage { Idle, Start, Recovery, Final, Queued, Result };
	ManagerAccess& access_;
	ManagerOwnerSession& owner_;
	ManagerWriteCoordinator& coordinator_;
	Enrollment& enrollment_;
	Store& store_;
	Port& port_;
	const std::uint32_t iterations_;
	Stage stage_=Stage::Idle;
	ManagerHttpPeer response_{};
	ManagerWriteTarget target_{};
	std::uint64_t channel_=0,id_=0,fido_=0,ticket_=0;
	std::uint32_t generation_=0,started_=0,last_=0;
	bool delivered_=false;
	std::uint8_t result_=0;
	static std::uint64_t readId(const char* p){ std::uint64_t n=0; for(unsigned i=0;i<8;++i){ n|=std::uint64_t(static_cast<unsigned char>(p[i]))<<(8*i); } return n; }
	static void writeId(std::uint8_t* p,std::uint64_t id){ for(unsigned i=0;i<8;++i){ p[i]=static_cast<std::uint8_t>(id>>(8*i)); } }
	bool allowed(const ManagerHttpPeer& p){ return p.connection && p.channel && p.usbManagement && p.transport==ManagerTransport::VerifiedHttps && access_.admit(ManagerOperation::OwnerAuthenticate,{p.transport,false,false,false,false,p.generation}) && port_.connected(p.channel,p.generation); }
	bool same(const ManagerHttpPeer& p) const{ return p.channel==channel_ && p.generation==generation_; }
	bool live(){
		const auto now=port_.clock();
		if(!channel_ || !fido_ || coordinator_.fidoGeneration()!=fido_ || now-last_>=0x80000000u || now-started_>=120000u || !access_.admit(ManagerOperation::OwnerAuthenticate,{ManagerTransport::VerifiedHttps,false,false,false,false,generation_}) || !port_.connected(channel_,generation_)){ return false; }
		last_=now; return true;
	}
	bool writing(){ return live() && ticket_ && coordinator_.canContinue(ticket_,port_.clock()); }
	void release(){ if(ticket_){ coordinator_.finishWrite(ticket_); ticket_=0; } if(target_.target){ coordinator_.cancelReservation(target_); target_={}; } }
	void clear(){ enrollment_.cancel(); release(); stage_=Stage::Idle; response_={}; channel_=id_=fido_=0; generation_=started_=last_=0; delivered_=false; result_=0; }
	void finish(std::uint8_t result){ enrollment_.cancel(); release(); stage_=Stage::Result; result_=result; }
	bool virgin(){
		const auto ticket=coordinator_.beginRead(port_.clock()); if(!ticket){ return false; }
		const bool ok=store_.initialState()==EnrollmentStoreState::Virgin;
		return coordinator_.finishRead(ticket) && ok && live();
	}
	bool reserve(){
		if(!virgin() || !coordinator_.reserveEnrollment(channel_,ManagerTransport::VerifiedHttps,port_.clock(),true,target_)){ return false; }
		id_=target_.target; return true;
	}
	bool beginWrite(){
		if(!live() || !coordinator_.reservationValid(target_,port_.clock())){ return false; }
		const bool virgin=store_.initialState()==EnrollmentStoreState::Virgin;
		if(!live()){ return false; }
		ticket_=coordinator_.beginEnrollment(target_,ManagerTransport::VerifiedHttps,port_.clock(),virgin);
		if(!ticket_){ return false; }
		target_={}; return writing();
	}
	S reply(const ManagerHttpPeer& p){ response_=p; delivered_=false; return S::Ok; }
	S reject(S status){ clear(); return status; }
public:
	ManagerHttpEnrollment(ManagerAccess& access,ManagerOwnerSession& owner,ManagerWriteCoordinator& coordinator,Enrollment& enrollment,Store& store,Port& port,std::uint32_t iterations):access_(access),owner_(owner),coordinator_(coordinator),enrollment_(enrollment),store_(store),port_(port),iterations_(iterations){}
	~ManagerHttpEnrollment(){ clear(); }
	ManagerHttpEnrollment(const ManagerHttpEnrollment&)=delete;
	ManagerHttpEnrollment& operator=(const ManagerHttpEnrollment&)=delete;
	static bool matches(const ManagerHttpRequest& r){ return r.post && (r.path.equals("/api/v1/owner-enrollment-prepare") || r.path.equals("/api/v1/owner-enrollment-begin") || r.path.equals("/api/v1/owner-enrollment-confirm") || r.path.equals("/api/v1/owner-enrollment-commit") || r.path.equals("/api/v1/owner-enrollment-status") || r.path.equals("/api/v1/owner-enrollment-cancel")); }
	void poll(){
		if(stage_==Stage::Idle){ return; }
		if(!live() || ((stage_==Stage::Start || stage_==Stage::Final) && !coordinator_.reservationValid(target_,port_.clock())) || (stage_==Stage::Queued && !writing())){ clear(); return; }
		auto now=[&](){ return port_.clock(); }; auto connected=[&](std::uint64_t channel){ return channel==channel_ && live(); };
		enrollment_.poll(now,connected);
		if((stage_==Stage::Recovery && enrollment_.state()!=EnrollmentState::AwaitRecoveryConfirmation) || ((stage_==Stage::Final || stage_==Stage::Queued) && enrollment_.state()!=EnrollmentState::Confirmed)){ clear(); }
	}
	S dispatch(const ManagerHttpRequest& r,const ManagerHttpPeer& p,std::uint32_t,std::uint8_t* out,std::size_t cap,std::size_t& written){
		written=0; poll();
		if(!matches(r)){ return S::NotFound; }
		if(!allowed(p)){ return S::Denied; }
		if(response_.connection){ return S::Busy; }
		if(r.path.equals("/api/v1/owner-enrollment-prepare")){
			if(r.body.size || !out || cap<8 || iterations_<ManagerKdfMin || iterations_>ManagerKdfMax){ return S::Invalid; }
			if(enrollment_.state()==EnrollmentState::Saved || enrollment_.state()==EnrollmentState::CommitUncertain){ return S::Denied; }
			if(stage_!=Stage::Idle && !(stage_==Stage::Result && same(p))){ return S::Busy; }
			clear(); channel_=p.channel; generation_=p.generation; fido_=coordinator_.fidoGeneration(); started_=last_=port_.clock();
			if(!live() || !reserve()){ return reject(S::Denied); }
			stage_=Stage::Start; writeId(out,id_); written=8; return reply(p);
		}
		if(stage_==Stage::Idle || !same(p) || !delivered_){ return S::Denied; }
		if(!r.body.data || r.body.size<8 || readId(r.body.data)!=id_){ return S::Denied; }
		if(r.path.equals("/api/v1/owner-enrollment-begin")){
			if(stage_!=Stage::Start || r.body.size<8+ManagerPasswordMin || r.body.size>8+ManagerPasswordMax || !out || cap<32){ return reject(S::Invalid); }
			if(!beginWrite()){ return reject(S::Denied); }
			auto now=[&](){ return port_.clock(); }; auto connected=[&](std::uint64_t channel){ return channel==channel_ && writing(); }; auto rng=[&](std::uint8_t* data,std::size_t n){ return writing() && port_.random(data,n) && writing(); };
			SecretBuffer<32> token;
			const bool ok=enrollment_.begin(channel_,p.transport,true,now,connected,reinterpret_cast<const std::uint8_t*>(r.body.data+8),r.body.size-8,iterations_,rng) && enrollment_.takeRecovery(channel_,now,connected,token) && writing();
			release(); if(!ok || !live()){ return reject(S::Denied); }
			std::copy_n(token.data(),token.size(),out); written=token.size(); stage_=Stage::Recovery; return reply(p);
		}
		if(r.path.equals("/api/v1/owner-enrollment-confirm")){
			if(stage_!=Stage::Recovery || r.body.size!=40 || !out || cap<8){ return reject(S::Invalid); }
			auto now=[&](){ return port_.clock(); }; auto connected=[&](std::uint64_t channel){ return channel==channel_ && live(); };
			if(!enrollment_.confirmRecovery(channel_,now,connected,reinterpret_cast<const std::uint8_t*>(r.body.data+8),32) || !reserve()){ return reject(S::Denied); }
			stage_=Stage::Final; writeId(out,id_); written=8; return reply(p);
		}
		if(r.body.size!=8 || !out || cap<1){ return S::Invalid; }
		if(r.path.equals("/api/v1/owner-enrollment-commit")){
			if(stage_!=Stage::Final){ return S::Conflict; }
			if(!beginWrite()){ return reject(S::Denied); }
			// HTTP処理内では保存しない。応答配送後に外側ループでだけ不可逆処理を行う。
			stage_=Stage::Queued; out[0]=1; written=1; return reply(p);
		}
		if(r.path.equals("/api/v1/owner-enrollment-status")){
			if(stage_!=Stage::Queued && stage_!=Stage::Result){ return S::Conflict; }
			out[0]=stage_==Stage::Queued?1:result_; written=1; return reply(p);
		}
		if(stage_==Stage::Result){ return S::Conflict; }
		finish(3); out[0]=3; written=1; return reply(p);
	}
	bool permit(const ManagerHttpPeer& p,std::uint32_t){
		poll(); return response_.connection && p.connection==response_.connection && same(p) && allowed(p);
	}
	void responseComplete(std::uint64_t connection,bool delivered,std::uint32_t now){
		if(!connection || connection!=response_.connection){ return; }
		const bool ok=delivered && permit(response_,now); response_={}; if(!ok){ clear(); }else{ delivered_=true; }
	}
	void channelClosed(std::uint64_t channel){ if(channel && channel==channel_){ clear(); } }
	// commitは外側の安全なFlash実行文脈に限定する。失敗・結果不明で再試行しない。
	void advance(){
		poll(); if(stage_!=Stage::Queued || response_.connection || !delivered_ || !port_.writeReady()){ return; }
		auto now=[&](){ return port_.clock(); }; auto connected=[&](std::uint64_t channel){ return channel==channel_ && writing(); };
		auto guard=[&](){ return writing() && port_.writePermitted() && writing(); };
		owner_.lock(); const auto result=enrollment_.commit(channel_,now,connected,guard); owner_.lock();
		if(result==EnrollmentCommit::Saved){ finish(2); }else if(result==EnrollmentCommit::Uncertain){ finish(4); }else{ finish(3); }
	}
	ManagerHttpRoute route(){
		return {this,matches,
			[](void* p,const ManagerHttpRequest& r,const ManagerHttpPeer& peer,std::uint32_t now,std::uint8_t* out,std::size_t cap,std::size_t& n){ return static_cast<ManagerHttpEnrollment*>(p)->dispatch(r,peer,now,out,cap,n); },
			[](void* p,const ManagerHttpPeer& peer,std::uint32_t now){ return static_cast<ManagerHttpEnrollment*>(p)->permit(peer,now); },
			[](void* p,std::uint64_t id,bool delivered,std::uint32_t now){ static_cast<ManagerHttpEnrollment*>(p)->responseComplete(id,delivered,now); },
			[](void* p,std::uint64_t channel){ static_cast<ManagerHttpEnrollment*>(p)->channelClosed(channel); }};
	}
};
}

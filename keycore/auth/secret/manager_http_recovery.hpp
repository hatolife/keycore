#pragma once
#include "manager_recovery.hpp"
#include "manager_secret_lifecycle.hpp"
#include <keycore/manager_http_router.hpp>
#include <keycore/manager_write_coordinator.hpp>
namespace keycore {
// 復旧専用の二段物理承認。両方の永続書込みは応答配送後の安全な外側実行区間に限定する。
// 同一Recovery/Store/Coordinatorを専有し、Portは信頼済み論理接続とFlash許可を供給する。
template<class Recovery,class Store,class Port> class ManagerHttpRecovery {
	using S=ManagerHttpStatus;
	enum class Stage { Idle, Start, QueuedTrial, Token, Confirm, Final, QueuedCommit, Result };
	ManagerAccess& access_; ManagerWriteCoordinator& coordinator_; ManagerSecretLifecycle& secrets_; Recovery& recovery_; Store& store_; Port& port_;
	const std::uint32_t iterations_;
	Stage stage_=Stage::Idle;
	ManagerHttpPeer response_{}; ManagerWriteTarget target_{};
	std::uint64_t channel_=0,id_=0,fido_=0,ticket_=0;
	std::uint32_t generation_=0,started_=0,last_=0;
	bool delivered_=false;
	std::uint8_t result_=0;
	SecretBuffer<32> previous_; SecretBuffer<ManagerPasswordMax> password_; std::size_t passwordSize_=0;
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
	void wipe(){ previous_.clear(); password_.clear(); passwordSize_=0; }
	void release(){ if(ticket_){ coordinator_.finishWrite(ticket_); ticket_=0; } if(target_.target){ coordinator_.cancelReservation(target_); target_={}; } }
	void clear(){ wipe(); recovery_.cancel(); release(); stage_=Stage::Idle; response_={}; channel_=id_=fido_=0; generation_=started_=last_=0; delivered_=false; result_=0; }
	void finish(std::uint8_t result){ wipe(); recovery_.cancel(); release(); stage_=Stage::Result; result_=result; }
	bool reserve(){
		const auto read=coordinator_.beginRead(port_.clock()); if(!read){ return false; }
		const bool occupied=store_.initialState()==EnrollmentStoreState::Occupied;
		if(!coordinator_.finishRead(read) || !occupied || !live() || !coordinator_.reserveRecovery(channel_,ManagerTransport::VerifiedHttps,port_.clock(),true,target_)){ return false; }
		id_=target_.target; return true;
	}
	bool beginWrite(){
		if(!live() || !coordinator_.reservationValid(target_,port_.clock())){ return false; }
		const bool occupied=store_.initialState()==EnrollmentStoreState::Occupied;
		if(!live()){ return false; }
		ticket_=coordinator_.beginRecovery(target_,ManagerTransport::VerifiedHttps,port_.clock(),occupied);
		if(!ticket_){ return false; } target_={}; return writing();
	}
	S reply(const ManagerHttpPeer& p){ response_=p; delivered_=false; return S::Ok; }
	S reject(S s){ clear(); return s; }
public:
	ManagerHttpRecovery(ManagerAccess& access,ManagerWriteCoordinator& coordinator,ManagerSecretLifecycle& secrets,Recovery& recovery,Store& store,Port& port,std::uint32_t iterations):access_(access),coordinator_(coordinator),secrets_(secrets),recovery_(recovery),store_(store),port_(port),iterations_(iterations){}
	~ManagerHttpRecovery(){ clear(); }
	ManagerHttpRecovery(const ManagerHttpRecovery&)=delete;
	ManagerHttpRecovery& operator=(const ManagerHttpRecovery&)=delete;
	static bool matches(const ManagerHttpRequest& r){ return r.post && (r.path.equals("/api/v1/owner-recovery-prepare") || r.path.equals("/api/v1/owner-recovery-begin") || r.path.equals("/api/v1/owner-recovery-token") || r.path.equals("/api/v1/owner-recovery-confirm") || r.path.equals("/api/v1/owner-recovery-commit") || r.path.equals("/api/v1/owner-recovery-status") || r.path.equals("/api/v1/owner-recovery-cancel")); }
	void poll(){
		if(stage_==Stage::Idle){ return; }
		if(!live() || ((stage_==Stage::Start || stage_==Stage::Final) && !coordinator_.reservationValid(target_,port_.clock())) || ((stage_==Stage::QueuedTrial || stage_==Stage::QueuedCommit) && !writing())){ clear(); return; }
		recovery_.poll([&](){ return port_.clock(); },[&](std::uint64_t c){ return c==channel_ && live(); });
		const auto state=recovery_.state();
		if((stage_==Stage::Token && state!=EnrollmentState::AwaitRecoveryDelivery) || (stage_==Stage::Confirm && state!=EnrollmentState::AwaitRecoveryConfirmation) || ((stage_==Stage::Final || stage_==Stage::QueuedCommit) && state!=EnrollmentState::Confirmed)){ clear(); }
	}
	S dispatch(const ManagerHttpRequest& r,const ManagerHttpPeer& p,std::uint32_t,std::uint8_t* out,std::size_t cap,std::size_t& written){
		written=0; poll(); if(!matches(r)){ return S::NotFound; } if(!allowed(p)){ return S::Denied; } if(response_.connection){ return S::Busy; }
		if(r.path.equals("/api/v1/owner-recovery-prepare")){
			if(r.body.size || !out || cap<8 || iterations_<ManagerKdfMin || iterations_>ManagerKdfMax){ return S::Invalid; }
			if(recovery_.state()==EnrollmentState::CommitUncertain){ return S::Denied; }
			if(stage_!=Stage::Idle && !(stage_==Stage::Result && same(p))){ return S::Busy; }
			clear(); channel_=p.channel; generation_=p.generation; fido_=coordinator_.fidoGeneration(); started_=last_=port_.clock();
			if(!live() || !reserve()){ return reject(S::Denied); }
			stage_=Stage::Start; writeId(out,id_); written=8; return reply(p);
		}
		if(stage_==Stage::Idle || !same(p) || !delivered_ || !r.body.data || r.body.size<8 || readId(r.body.data)!=id_){ return S::Denied; }
		if(r.path.equals("/api/v1/owner-recovery-begin")){
			if(stage_!=Stage::Start || r.body.size<40+ManagerPasswordMin || r.body.size>40+ManagerPasswordMax || !out || cap<1){ return reject(S::Invalid); }
			if(!beginWrite()){ return reject(S::Denied); }
			secrets_.lockAll(); const auto* bytes=reinterpret_cast<const std::uint8_t*>(r.body.data); passwordSize_=r.body.size-40;
			std::copy_n(bytes+8,32,previous_.data()); std::copy_n(bytes+40,passwordSize_,password_.data());
			stage_=Stage::QueuedTrial; out[0]=1; written=1; return reply(p);
		}
		if(r.path.equals("/api/v1/owner-recovery-token")){
			if(stage_!=Stage::Token || r.body.size!=8 || !out || cap<32){ return reject(S::Invalid); }
			SecretBuffer<32> token;
			if(!recovery_.takeRecovery(channel_,[&](){return port_.clock();},[&](std::uint64_t c){return c==channel_ && live();},token)){ return reject(S::Denied); }
			std::copy_n(token.data(),32,out); written=32; stage_=Stage::Confirm; return reply(p);
		}
		if(r.path.equals("/api/v1/owner-recovery-confirm")){
			if(stage_!=Stage::Confirm || r.body.size!=40 || !out || cap<8){ return reject(S::Invalid); }
			if(!recovery_.confirmRecovery(channel_,[&](){return port_.clock();},[&](std::uint64_t c){return c==channel_ && live();},reinterpret_cast<const std::uint8_t*>(r.body.data+8),32) || !reserve()){ return reject(S::Denied); }
			stage_=Stage::Final; writeId(out,id_); written=8; return reply(p);
		}
		if(r.body.size!=8 || !out || cap<1){ return S::Invalid; }
		if(r.path.equals("/api/v1/owner-recovery-commit")){
			if(stage_!=Stage::Final){ return S::Conflict; }
			if(!beginWrite()){ return reject(S::Denied); }
			stage_=Stage::QueuedCommit; out[0]=1; written=1; return reply(p);
		}
		if(r.path.equals("/api/v1/owner-recovery-status")){
			if(stage_==Stage::Token){ out[0]=5; }else if(stage_==Stage::QueuedTrial || stage_==Stage::QueuedCommit){ out[0]=1; }else if(stage_==Stage::Result){ out[0]=result_; }else{ return S::Conflict; }
			written=1; return reply(p);
		}
		if(stage_==Stage::Result){ return S::Conflict; }
		finish(3); out[0]=3; written=1; return reply(p);
	}
	bool permit(const ManagerHttpPeer& p,std::uint32_t){ poll(); return response_.connection && p.connection==response_.connection && same(p) && allowed(p); }
	void responseComplete(std::uint64_t connection,bool delivered,std::uint32_t now){
		if(!connection || connection!=response_.connection){ return; }
		const bool ok=delivered && permit(response_,now); response_={}; if(!ok){ clear(); }else{ delivered_=true; }
	}
	void channelClosed(std::uint64_t channel){ if(channel && channel==channel_){ clear(); } }
	void advance(){
		poll(); if((stage_!=Stage::QueuedTrial && stage_!=Stage::QueuedCommit) || response_.connection || !delivered_ || !port_.writeReady()){ return; }
		auto now=[&](){ return port_.clock(); }; auto guard=[&](){ return writing() && port_.writePermitted() && writing(); }; auto connected=[&](std::uint64_t c){ return c==channel_ && guard(); };
		if(stage_==Stage::QueuedTrial){
			auto rng=[&](std::uint8_t* p,std::size_t n){ return guard() && port_.random(p,n) && guard(); };
			secrets_.lockAll(); const bool ok=guard() && recovery_.begin(channel_,ManagerTransport::VerifiedHttps,true,now,connected,previous_,password_.data(),passwordSize_,iterations_,rng) && guard();
			wipe(); release(); if(!ok){ finish(recovery_.state()==EnrollmentState::CommitUncertain?4:3); }else{ stage_=Stage::Token; } return;
		}
		const auto r=recovery_.commit(channel_,now,connected,guard); secrets_.lockAll();
		if(r==EnrollmentCommit::Saved){ finish(2); }else if(r==EnrollmentCommit::Uncertain){ finish(4); }else{ finish(3); }
	}
	ManagerHttpRoute route(){
		return {this,matches,[](void* p,const ManagerHttpRequest& r,const ManagerHttpPeer& peer,std::uint32_t now,std::uint8_t* out,std::size_t cap,std::size_t& n){ return static_cast<ManagerHttpRecovery*>(p)->dispatch(r,peer,now,out,cap,n); },
			[](void* p,const ManagerHttpPeer& peer,std::uint32_t now){ return static_cast<ManagerHttpRecovery*>(p)->permit(peer,now); },
			[](void* p,std::uint64_t id,bool ok,std::uint32_t now){ static_cast<ManagerHttpRecovery*>(p)->responseComplete(id,ok,now); },
			[](void* p,std::uint64_t channel){ static_cast<ManagerHttpRecovery*>(p)->channelClosed(channel); }};
	}
};
}

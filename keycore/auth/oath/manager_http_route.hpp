#pragma once
#include "manager_service.hpp"
#include <keycore/manager_http_router.hpp>
namespace keycore {
// 検証済みHTTPSの交換層に登録するためのOATH専用ルート。製品での登録は保護Store成立後に行う。
// ServiceとClockは同じ所有者・鍵保持・Coordinator・単調時計を使用する。
template<class Service,class Clock> class OathManagerHttpRoute {
	using S=ManagerHttpStatus;
	ManagerAccess& access_; ManagerOwnerSession& owner_; ManagerSecretLifecycle& lifecycle_; ManagerWriteCoordinator& coordinator_; Service& service_; Clock& clock_;
	ManagerHttpPeer response_{}; std::uint32_t session_=0,started_=0; std::uint64_t lease_=0,fido_=0,reservation_=0,feature_=0,fresh_=0; bool code_=false,denied_=false,stateReply_=false; std::uint8_t state_=0; OathCodeWindow window_{};
	std::uint32_t now(){ return static_cast<std::uint32_t>(clock_()); }
	bool peer(const ManagerHttpPeer& p) const{ return coordinator_.usesAccess(access_) && p.usbManagement && p.channel && p.connection && p.transport==ManagerTransport::VerifiedHttps && p.generation==access_.generation() && access_.mode()==ManagerMode::Secure; }
	bool same(const ManagerHttpPeer& p) const{ return peer(p) && p.channel==response_.channel && p.connection==response_.connection && p.generation==response_.generation; }
	void clear(){ response_={}; session_=started_=0; lease_=fido_=reservation_=feature_=fresh_=0; code_=denied_=stateReply_=false; state_=0; window_={}; }
	static std::uint64_t read(const char* p,unsigned n){ std::uint64_t v=0; for(unsigned i=0;i<n;++i){ v|=std::uint64_t(static_cast<unsigned char>(p[i]))<<(8*i); } return v; }
	static void put(std::uint8_t* p,std::uint64_t v,unsigned n){ for(unsigned i=0;i<n;++i){ p[i]=static_cast<std::uint8_t>(v>>(8*i)); } }
	static S status(OwnerLogWrite w){ switch(w){ case OwnerLogWrite::Saved: return S::Ok; case OwnerLogWrite::Denied: return S::Denied; case OwnerLogWrite::Conflict: return S::Conflict; case OwnerLogWrite::Full: return S::Busy; default: return S::Failed; } }
	// KCOL v1/v2: ヘッダー12B、各項目は固定18/21Bとissuer/accountのUTF-8。v2は追加認可マスク3Bを含む。
	static bool encodeList(const typename Service::Entries& entries,std::uint32_t generation,std::uint8_t* out,std::size_t cap,std::size_t& written){
		if(!generation || !out || cap<12){ return false; }
		bool extended=false;
		for(const auto& e:entries){ if(e.id){ const auto& p=e.metadata.policy; if(!p.valid()){ return false; } if(p.enabled!=OathRecordPolicy::All || p.fresh || p.physical){ extended=true; } } }
		const unsigned header=extended?21u:18u; std::size_t size=12; unsigned count=0;
		for(const auto& e:entries){ if(!e.id){ continue; } const auto& m=e.metadata; if(m.issuerSize>m.issuer.size() || !m.accountSize || m.accountSize>m.account.size() || header+m.issuerSize+m.accountSize>cap-size){ return false; } size+=header+m.issuerSize+m.accountSize; ++count; }
		if(count>255){ return false; }
		out[0]='K'; out[1]='C'; out[2]='O'; out[3]='L'; out[4]=extended?2:1; out[5]=static_cast<std::uint8_t>(count); out[6]=out[7]=0; put(out+8,generation,4);
		std::size_t at=12;
		for(const auto& e:entries){ if(!e.id){ continue; } const auto& m=e.metadata; put(out+at,e.id,8); out[at+8]=static_cast<std::uint8_t>(m.kind); out[at+9]=m.hash; out[at+10]=m.digits; out[at+11]=m.exhausted?1:0; put(out+at+12,m.period,2); put(out+at+14,m.issuerSize,2); put(out+at+16,m.accountSize,2); if(extended){ out[at+18]=m.policy.enabled; out[at+19]=m.policy.fresh; out[at+20]=m.policy.physical; } at+=header; std::copy_n(m.issuer.data(),m.issuerSize,out+at); at+=m.issuerSize; std::copy_n(m.account.data(),m.accountSize,out+at); at+=m.accountSize; }
		written=size; return true;
	}
	// ワイヤー上の操作番号はManagerOperation/ManagerWriteKindとは独立した固定値とする。
	static bool decodePrepare(const ManagerHttpView& body,OathManagerRequest& r,const std::uint8_t*& data,std::size_t& size){
		data=nullptr; size=0; const auto* p=body.data; if(!p || !body.size){ return false; }
		switch(static_cast<unsigned char>(p[0])){
		case 1: if(body.size!=5+OathRecordBytes){ return false; } r.kind=ManagerWriteKind::RegisterOtp; r.generation=static_cast<std::uint32_t>(read(p+1,4)); data=reinterpret_cast<const std::uint8_t*>(p+5); size=OathRecordBytes; return r.generation!=0;
		case 2: if(body.size!=13){ return false; } r.kind=ManagerWriteKind::DeleteOtp; r.generation=static_cast<std::uint32_t>(read(p+1,4)); r.id=read(p+5,8); return r.generation && r.id;
		case 3: if(body.size!=13){ return false; } r.kind=ManagerWriteKind::SynchronizeOtpTime; r.utcMs=read(p+1,8); r.uncertaintyMs=static_cast<std::uint32_t>(read(p+9,4)); return r.uncertaintyMs<=OathClock::MaxUncertaintyMs && r.utcMs<=UINT64_MAX-OathClock::MaxAgeMs;
		case 4: case 5: if(body.size!=9){ return false; } r.kind=ManagerWriteKind::ReadOtpCodeFresh; r.id=read(p+1,8); r.copy=p[0]==5; return r.id!=0;
		case 6: if(body.size!=15){ return false; } r.kind=ManagerWriteKind::SetOtpBinding; r.generation=static_cast<std::uint32_t>(read(p+1,4)); r.id=read(p+5,8); r.layer=static_cast<unsigned char>(p[13]); r.key=static_cast<unsigned char>(p[14]); return r.generation && r.layer<32 && r.key<64;
		case 7: if(body.size!=1){ return false; } r.kind=ManagerWriteKind::UnlockOtpFeature; return true;
		case 8: case 9: if(body.size!=9){ return false; } r.kind=ManagerWriteKind::ReadOtpCodePhysicalFresh; r.id=read(p+1,8); r.copy=p[0]==9; return r.id!=0;
		case 10: if(body.size!=17 || p[16]!=1){ return false; } r.kind=ManagerWriteKind::ChangeOtpPolicy; r.generation=static_cast<std::uint32_t>(read(p+1,4)); r.id=read(p+5,8); r.policy={static_cast<std::uint8_t>(p[13]),static_cast<std::uint8_t>(p[14]),static_cast<std::uint8_t>(p[15])}; r.confirmed=true; return r.generation && r.id && r.policy.valid();
		case 11: if(body.size!=9){ return false; } r.kind=ManagerWriteKind::AuthorizePhysicalOtpFresh; r.id=read(p+1,8); return r.id!=0;
		default: return false;
		}
	}
public:
	OathManagerHttpRoute(ManagerAccess& access,ManagerOwnerSession& owner,ManagerSecretLifecycle& lifecycle,ManagerWriteCoordinator& coordinator,Service& service,Clock& clock):access_(access),owner_(owner),lifecycle_(lifecycle),coordinator_(coordinator),service_(service),clock_(clock){}
	OathManagerHttpRoute(const OathManagerHttpRoute&)=delete;
	OathManagerHttpRoute& operator=(const OathManagerHttpRoute&)=delete;
	static bool matches(const ManagerHttpRequest& r){ return r.post && (r.path.equals("/api/v1/oath-list") || (Service::SupportsBindings && r.path.equals("/api/v1/oath-bindings")) || (Service::SupportsFeatureUnlock && (r.path.equals("/api/v1/oath-feature-status") || r.path.equals("/api/v1/oath-feature-lock"))) || r.path.equals("/api/v1/oath-prepare") || r.path.equals("/api/v1/oath-auth-begin") || r.path.equals("/api/v1/oath-commit") || r.path.equals("/api/v1/oath-cancel")); }
	// 応答を生成した同じ接続・ログイン・解除・FIDO世代のみ許可し、一度失効した応答を復活させない。
	bool permit(const ManagerHttpPeer& p,std::uint32_t){
		if(!response_.connection || denied_ || !same(p)){ return false; }
		const auto current=now();
		if(current-started_>=5000u || owner_.sessionId(p.channel,current)!=session_ || (!stateReply_ && lifecycle_.managerLease(p.channel,current)!=lease_) || coordinator_.fidoGeneration()!=fido_ || (reservation_ && !service_.validFor(p,reservation_)) || (code_ && !service_.codeCurrent(window_)) || (feature_ && !service_.featureUnlockCurrent(feature_)) || (fresh_ && !service_.physicalFreshCurrent(fresh_))){ denied_=true; return false; }
		if(stateReply_){ std::uint8_t currentState=0; if(!service_.featureStatus(p,currentState) || currentState!=state_){ denied_=true; return false; } }
		return true;
	}
	S dispatch(const ManagerHttpRequest& r,const ManagerHttpPeer& p,std::uint32_t,std::uint8_t* out,std::size_t cap,std::size_t& written){
		written=0; if(!matches(r)){ return S::NotFound; } if(!peer(p)){ return S::Denied; } if(response_.connection){ return S::Busy; }
		const auto session=owner_.sessionId(p.channel,now()); const auto lease=lifecycle_.managerLease(p.channel,now()); const auto fido=coordinator_.fidoGeneration();
		const bool lock=r.path.equals("/api/v1/oath-feature-lock"),stateRequest=lock || r.path.equals("/api/v1/oath-feature-status");
		if(!session || (!stateRequest && !lease) || !fido){ return S::Denied; }
		if(stateRequest){
			if(r.body.size || !out || cap<1){ return S::Invalid; }
			if((lock && !service_.lockFeatureFor(p)) || !service_.featureStatus(p,state_)){ return S::Denied; }
			stateReply_=true; out[0]=state_; written=1;
		}else if(r.path.equals("/api/v1/oath-list")){
			if(r.body.size || !out || cap<12){ return S::Invalid; }
			typename Service::Entries entries{}; std::uint32_t generation=0;
			if(!service_.list(p,entries,generation) || !encodeList(entries,generation,out,cap,written)){ return S::Failed; }
		}else if(r.path.equals("/api/v1/oath-bindings")){
			// 保存世代4B、許可物理位置マスク8B、KCOB画像。シードやコードは含めない。
			if(r.body.size || !out || cap<28){ return S::Invalid; }
			std::uint32_t generation=0; std::uint64_t allowed=0; std::size_t size=0;
			if(!service_.listBindingImage(p,out+12,cap-12,size,generation,allowed)){ return S::Failed; }
			put(out,generation,4); put(out+4,allowed,8); written=12+size;
		}else if(r.path.equals("/api/v1/oath-prepare")){
			OathManagerRequest request{}; const std::uint8_t* data=nullptr; std::size_t size=0;
			if(!out || cap<8 || !decodePrepare(r.body,request,data,size)){ return S::Invalid; }
			reservation_=service_.prepare(p,request,data,size); if(!reservation_){ return S::Denied; } put(out,reservation_,8); written=8;
		}else{
			if(!r.body.data || r.body.size!=8){ return S::Invalid; } const auto id=read(r.body.data,8); if(!id){ return S::Invalid; }
			if(r.path.equals("/api/v1/oath-auth-begin")){
				if(!out || cap<4){ return S::Invalid; } const auto attempt=service_.beginReauth(p,id); if(!attempt){ return S::Denied; } reservation_=id; put(out,attempt,4); written=4;
			}else if(r.path.equals("/api/v1/oath-commit")){
				// 容量不足でHOTPを消費しない。応答はID8B・桁数1B・コード0/6/8Bとする。
				if(!out || cap<17){ return S::Invalid; } OathManagerReply reply; const auto result=status(service_.commit(p,id,reply)); if(result!=S::Ok){ return result; }
				if(reply.digits!=0 && reply.digits!=6 && reply.digits!=8){ return S::Failed; }
				put(out,reply.id,8); out[8]=static_cast<std::uint8_t>(reply.digits); std::copy_n(reply.code.data(),reply.digits,out+9); written=9+reply.digits; code_=reply.digits!=0; window_=reply.window; feature_=reply.featureLease; fresh_=reply.freshGrant;
			}else if(!service_.cancelFor(p,id)){ return S::Denied; }
		}
		response_=p; session_=session; lease_=lease; fido_=fido; started_=now();
		if(!permit(p,started_)){ if(out){ volatile std::uint8_t* bytes=out; for(std::size_t i=0;i<written;++i){ bytes[i]=0; } } written=0; responseComplete(p.connection,false,started_); return S::Failed; }
		return S::Ok;
	}
	// 未配送の予約・認証試行を取り消す。確定済みHOTP等は巻き戻さない。
	void responseComplete(std::uint64_t connection,bool delivered,std::uint32_t){ if(!connection || response_.connection!=connection){ return; } const bool ok=delivered && permit(response_,now()); if(reservation_ && !ok){ service_.cancelFor(response_,reservation_); } if(feature_){ service_.finishFeatureUnlock(feature_,ok); } if(fresh_){ service_.finishPhysicalFresh(fresh_,ok); } clear(); }
	void channelClosed(std::uint64_t channel){ if(channel && response_.channel==channel){ if(feature_){ service_.finishFeatureUnlock(feature_,false); } if(fresh_){ service_.finishPhysicalFresh(fresh_,false); } clear(); } service_.channelClosed(channel); lifecycle_.channelClosed(channel); }
	ManagerHttpRoute route(){ return {this,matches,
		[](void* self,const ManagerHttpRequest& r,const ManagerHttpPeer& p,std::uint32_t n,std::uint8_t* out,std::size_t cap,std::size_t& written){ return static_cast<OathManagerHttpRoute*>(self)->dispatch(r,p,n,out,cap,written); },
		[](void* self,const ManagerHttpPeer& p,std::uint32_t n){ return static_cast<OathManagerHttpRoute*>(self)->permit(p,n); },
		[](void* self,std::uint64_t id,bool delivered,std::uint32_t n){ static_cast<OathManagerHttpRoute*>(self)->responseComplete(id,delivered,n); },
		[](void* self,std::uint64_t channel){ static_cast<OathManagerHttpRoute*>(self)->channelClosed(channel); }}; }
};
}

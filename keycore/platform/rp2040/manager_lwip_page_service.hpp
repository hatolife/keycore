#pragma once
#include <keycore/manager_http_router.hpp>
namespace keycore {
// 同一Access・共有Coordinator・単一HTTPチャネルを使うBasic/Secureページの接続層。
// Trustは独立した信頼登録の世代とTLS開始を提供する。ページ・Trustは本オブジェクトより長寿命、通知は非再入とする。
template<class Basic,class Secure,class Trust> class ManagerLwipPageService {
	ManagerAccess& access_;
	Basic& basic_;
	Secure& secure_;
	Trust& trust_;
	ManagerHttpPeer channel_{};
	std::uint32_t trustGeneration_=0;
	std::uint64_t request_=0;
	bool permitted(const ManagerHttpPeer& p) const{
		if(!p.connection || !p.channel || !p.usbManagement || (p.transport!=ManagerTransport::Http && p.transport!=ManagerTransport::VerifiedHttps)){ return false; }
		if(p.transport==ManagerTransport::VerifiedHttps && !trust_.trustGeneration()){ return false; }
		return access_.admit(ManagerOperation::PublicInfo,{p.transport,false,false,false,false,p.generation});
	}
	bool bound(const ManagerHttpPeer& p) const{
		return channel_.channel && channel_.channel==p.channel && channel_.generation==p.generation && channel_.transport==p.transport && (!secure() || trustGeneration_==trustGeneration()) && permitted(p);
	}
	bool secure() const{ return channel_.transport==ManagerTransport::VerifiedHttps; }
public:
	ManagerLwipPageService(ManagerAccess& access,Basic& basic,Secure& securePage,Trust& trust):access_(access),basic_(basic),secure_(securePage),trust_(trust){}
	ManagerLwipPageService(const ManagerLwipPageService&)=delete;
	ManagerLwipPageService& operator=(const ManagerLwipPageService&)=delete;
	std::uint32_t clock(){ return basic_.clock(); }
	std::uint32_t trustGeneration() const{ return trust_.trustGeneration(); }
	template<class Tls,class Bio> bool startTls(Tls& tls,Bio& bio,std::uint32_t generation){ return generation && generation==trustGeneration() && access_.mode()==ManagerMode::Secure && trust_.startTls(tls,bio,generation); }
	bool random(std::uint8_t* out,std::size_t n){
		if(access_.mode()==ManagerMode::Basic){ return basic_.random(out,n); }
		return access_.mode()==ManagerMode::Secure && trustGeneration() && secure_.random(out,n);
	}
	// GETで論理チャネルを固定する。モード変更後は旧チャネルのclose通知まで再入場しない。
	bool render(const ManagerHttpRequest& r,const ManagerHttpPeer& p,const char* csrf,char* out,std::size_t cap,std::size_t& n,ManagerHttpView* tail){
		n=0; if(tail){ *tail={}; }
		if(r.post || channel_.channel || !permitted(p)){ return false; }
		channel_=p; request_=p.connection;
		trustGeneration_=secure()?trustGeneration():0;
		if(secure()){ return secure_.render(r,p,csrf,out,cap,n,tail); }
		return basic_.render(r,p,csrf,out,cap,n,tail);
	}
	ManagerHttpStatus api(const ManagerHttpRequest& r,const ManagerHttpPeer& p,std::uint32_t now,std::uint8_t* out,std::size_t cap,std::size_t& n){
		n=0; if(!r.post || request_ || !bound(p)){ return ManagerHttpStatus::Denied; }
		request_=p.connection;
		if(secure()){ return secure_.api(r,p,now,out,cap,n); }
		return basic_.api(r,p,now,out,cap,n);
	}
	bool permit(const ManagerHttpPeer& p){
		if(p.connection!=request_ || !bound(p)){ return false; }
		if(secure()){ return secure_.permit(p) && bound(p); }
		return basic_.permit(p) && bound(p);
	}
	// モード変更後も旧ページへ終了通知を届ける。ページ内Routerが要求番号の一致を検査する。
	void responseComplete(std::uint64_t id,bool ok){
		if(!channel_.channel || !id || id!=request_){ return; }
		ok=ok && bound(channel_); request_=0;
		if(secure()){ secure_.responseComplete(id,ok); }
		else{ basic_.responseComplete(id,ok); }
	}
	// HTTP確定の配送後に呼ぶ。復元を別の論理チャネル・信頼世代へ持ち越さない。
	// 書込み許可にはボード固有の排他条件が引き続き必要。
	template<class Restore,class WritePermitted> void advanceHistoryRestore(Restore& restore,WritePermitted writePermitted){
		restore.advanceVerified([&](const ManagerHttpPeer& p){
			return secure() && bound(p) && secure_.permitsDeferredHistoryRestore(p) &&
				writePermitted() && bound(p) && secure_.permitsDeferredHistoryRestore(p);
		});
	}
	void channelClosed(std::uint64_t id){
		if(!id || id!=channel_.channel){ return; }
		const bool wasSecure=secure(); channel_={}; trustGeneration_=0; request_=0;
		if(wasSecure){ secure_.channelClosed(id); }
		else{ basic_.channelClosed(id); }
	}
};
}

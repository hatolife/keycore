#pragma once
#include <keycore/manager_http_exchange.hpp>
namespace keycore {
enum class ManagerUsbSendResult : std::uint8_t { Closed, Pending, AwaitDelivery };
// 管理専用USBネットワークのTCP/TLSポートとの境界。実netif、TLSの信頼確立、時計、乱数、配送確認はポートの責務とする。
// 単一実行文脈専用。ポートは返された接続番号だけをコールバックに拘束し、拒否・失効時には実接続と送信キューを破棄する。
// access/exchangeは同じManagerAccessを使い、このアダプターより長寿命とする。外部要求からnetifやtransportを生成しない。
template<std::size_t ReceiveCapacity=5120,std::size_t ResponseCapacity=5120,std::size_t SendChunk=512> class ManagerUsbHttp {
	static_assert(SendChunk>0 && SendChunk<=ResponseCapacity,"invalid HTTP send chunk");
	ManagerAccess& access_;
	ManagerHttpExchange<ReceiveCapacity,ResponseCapacity>& exchange_;
	const void* const netif_;
	std::uint32_t usbGeneration_=0;
	std::uint64_t serial_=0,connection_=0;
	std::size_t offset_=0;
	bool online_=false;
	enum class State : std::uint8_t { Idle, Receiving, Ready, Sending, AwaitDelivery };
	State state_=State::Idle;
	void clear(){ connection_=0; offset_=0; state_=State::Idle; }
	void abort(){ if(connection_){ exchange_.connectionClosed(connection_); } clear(); }
	bool same(std::uint64_t id) const{ return id && id==connection_; }
public:
	ManagerUsbHttp(ManagerAccess& access,ManagerHttpExchange<ReceiveCapacity,ResponseCapacity>& exchange,const void* netif):access_(access),exchange_(exchange),netif_(netif){}
	ManagerUsbHttp(const ManagerUsbHttp&)=delete;
	ManagerUsbHttp& operator=(const ManagerUsbHttp&)=delete;
	~ManagerUsbHttp(){ invalidateTransport(); }
	bool httpAllowed() const{ return online_ && access_.admit(ManagerOperation::PublicInfo,{ManagerTransport::Http,false,false,false,false,access_.generation()}); }
	// Secureの待受とTLS世代の拘束に使用する。信頼登録の証拠は通信ポートが別途供給する。
	std::uint32_t secureGeneration() const{ if(online_ && access_.admit(ManagerOperation::PublicInfo,{ManagerTransport::VerifiedHttps,false,false,false,false,access_.generation()})){ return access_.generation(); } return 0; }
	// USB世代の変化、suspend、unmountで論理チャネルごと失効する。物理モード選択は同期後に行う。
	bool syncLink(std::uint32_t generation,bool available){
		const bool online=generation && available && netif_ && exchange_.usesAccess(access_);
		if(generation!=usbGeneration_ || online!=online_){ invalidateTransport(); usbGeneration_=generation; online_=online; }
		return online_;
	}
	// TLS信頼喪失やnetif再設定も同じ失効境界へ通知する。HTTPへ降格しない。
	void invalidateTransport(){ access_.connectionChanged(); exchange_.close(); clear(); }
	bool poll(std::uint32_t now){
		if(!connection_){ exchange_.poll(now); return false; }
		if(!online_ || !exchange_.connectionValid(connection_,now)){ abort(); return false; }
		return true;
	}
	// ingressは実際の着信インターフェース。TLSは固定個体の信頼確立とハンドシェイク完了後だけVerifiedHttpsとする。
	std::uint64_t accept(const void* ingress,std::uint32_t generation,ManagerTransport transport,std::uint32_t now){
		poll(now);
		if(!online_ || !ingress || ingress!=netif_ || generation!=usbGeneration_ || connection_ || serial_==UINT64_MAX){ return 0; }
		const auto id=++serial_;
		if(!exchange_.begin(id,transport,true,now)){ return 0; }
		connection_=id; state_=State::Receiving; return id;
	}
	ManagerHttpResult receive(std::uint64_t id,std::uint32_t now,const char* data,std::size_t size){
		using R=ManagerHttpResult;
		if(!poll(now) || !same(id)){ return R::Forbidden; }
		if(state_!=State::Receiving){ abort(); return R::Invalid; }
		const auto result=exchange_.append(id,now,data,size);
		if(result==R::Ok){ state_=State::Ready; }
		else if(result!=R::Incomplete){ abort(); }
		return result;
	}
	template<class Clock,class Rng,class Render,class Api> bool prepare(std::uint64_t id,Clock clock,Rng rng,Render render,Api api){
		if(!poll(clock()) || !same(id) || state_!=State::Ready){ return false; }
		if(!exchange_.prepare(id,clock,rng,render,api)){ abort(); return false; }
		state_=State::Sending; return true;
	}
	// writeは即時に消費/コピーしたバイト数を返す。0は再試行可能、要求長超過はエラー。借用ポインタを保持しない。
	// TLSのWANT_WRITE時は同じ範囲で再試行する。送信キュー内の平文/暗号文の破棄はポートが保証する。
	template<class Permit,class Write> ManagerUsbSendResult send(std::uint64_t id,std::uint32_t now,Permit permit,Write write){
		using R=ManagerUsbSendResult;
		if(!poll(now) || !same(id)){ return R::Closed; }
		if(state_!=State::Sending && state_!=State::AwaitDelivery){ return R::Pending; }
		ManagerHttpView view; std::size_t total=0;
		if(!exchange_.viewAt(id,now,permit,offset_,view,total)){ abort(); return R::Closed; }
		if(state_==State::AwaitDelivery && offset_==total){ return R::AwaitDelivery; }
		if(!view.size || offset_>=total){ abort(); return R::Closed; }
		std::size_t size=view.size; if(size>SendChunk){ size=SendChunk; }
		const std::size_t written=write(view.data,size);
		if(written>size){ abort(); return R::Closed; }
		offset_+=written;
		if(offset_==total){ state_=State::AwaitDelivery; return R::AwaitDelivery; }
		return R::Pending;
	}
	// 全バイト受付だけでは完了としない。ポートが送信完了を確認し、実TCPを閉じる時に呼ぶ。
	template<class Permit> bool delivered(std::uint64_t id,std::uint32_t now,Permit permit){
		if(!poll(now) || !same(id)){ return false; }
		ManagerHttpView view; std::size_t total=0;
		if(state_!=State::AwaitDelivery || !exchange_.viewAt(id,now,permit,offset_,view,total) || offset_!=total){ abort(); return false; }
		const bool ok=exchange_.finish(id,now,true); clear(); return ok;
	}
	void disconnected(std::uint64_t id){ if(same(id)){ abort(); } }
};
}

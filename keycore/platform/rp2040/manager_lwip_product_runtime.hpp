#pragma once
#include "manager_lwip_page_service.hpp"
#include "manager_lwip_transport.hpp"
#include <type_traits>
#include <utility>

namespace keycore {
// 明示選択した製品ポート専用。Identity・両ページ・文字列・netifはこのRuntimeより長寿命。
// 同じNO_SYS文脈で処理し、ページ・書込み許可のコールバックはRuntimeへ再入しない。
template<class Basic,class Secure,class Identity,class Bio,std::size_t Receive=5120,
	std::size_t Response=5120,std::size_t Send=512,std::size_t ReadChunk=512,std::uint32_t Timeout=5000>
class ManagerLwipProductRuntime {
	static_assert(Secure::ProductPage,"Explicit product Secure page required");
	using Service=ManagerLwipPageService<Basic,Secure,Identity>;
	using Port=ManagerUsbHttp<Receive,Response,Send>;
	using Tls=typename std::remove_reference<decltype(std::declval<Identity&>().tls())>::type;

	Identity& identity_;
	Service service_;
	ManagerHttpChannel<Receive> channel_;
	ManagerHttpExchange<Receive,Response> exchange_;
	Port port_;
	// 先にTCP/TLSを閉じる。チャネルの終了通知時にもservice_とページは生存している。
	ManagerLwipTransport<Port,Service,Tls,Bio,ReadChunk,Timeout> transport_;

	bool pollTrust(){ return identity_.pollTrust([this](){ stop(); }); }
	bool pollTransport(std::uint32_t usb,bool usbAvailable){
		pollTrust();
		transport_.poll(usb,usbAvailable);
		return pollTrust();
	}
public:
	ManagerLwipProductRuntime(ManagerAccess& access,Basic& basic,Secure& secure,Identity& identity,
		struct netif& management,const char* host,const char* httpOrigin,const char* httpsOrigin,std::size_t maxBody,bool navigation=false)
		:identity_(identity),service_(access,basic,secure,identity),
		channel_(access,host,httpOrigin,httpsOrigin,maxBody,[](void* ctx,std::uint64_t id){ static_cast<Service*>(ctx)->channelClosed(id); },&service_,navigation),
		exchange_(channel_),port_(access,exchange_,&management),transport_(port_,service_,identity_.tls(),management){}
	ManagerLwipProductRuntime(const ManagerLwipProductRuntime&)=delete;
	ManagerLwipProductRuntime& operator=(const ManagerLwipProductRuntime&)=delete;
	void stop(){ transport_.stop(); }
	void revokeIdentity(){ identity_.revoke([this](){ stop(); }); }
	void poll(std::uint32_t usb,bool usbAvailable){ pollTransport(usb,usbAvailable); }
	// 確定応答の配送とリンク同期を済ませてから、同じSecureチャネルにだけ書込みの機会を与える。
	// Secureページが登録したRestoreを渡し、ボード固有の排他・Flash条件はここでは代用しない。
	template<class Restore,class WritePermitted> void pollWithHistoryRestore(std::uint32_t usb,bool usbAvailable,Restore& restore,WritePermitted permit){
		if(pollTransport(usb,usbAvailable)){
			service_.advanceHistoryRestore(restore,permit);
			pollTrust();
		}
	}
};
}

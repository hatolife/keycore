#pragma once
#include <keycore/manager_http_entropy.hpp>
#include <keycore/manager_http_router.hpp>
#include "rng_service.h"
namespace keycore {
// 共通補助乱数の受付だけを登録する。物理キー収集モードは提供しない。
inline ManagerHttpRoute managerEntropySupplementRoute(ManagerAccess& access){
	return {&access,
		[](const ManagerHttpRequest& r){ return r.post && r.path.equals("/api/v1/entropy-supplement"); },
		[](void* context,const ManagerHttpRequest& r,const ManagerHttpPeer& p,std::uint32_t,std::uint8_t*,std::size_t,std::size_t& written){
			using S=ManagerHttpStatus; using R=ManagerEntropyResult; written=0;
			if(!p.connection){ return S::Denied; }
			const auto& a=*static_cast<ManagerAccess*>(context);
			const ManagerEvidence e{p.transport,false,false,false,false,p.generation};
			switch(managerHttpEntropy(r,a,e,p.usbManagement,p.channel,[](const std::uint8_t* data,std::size_t size){ return keycore_rng_supplement(data,size)==0; })){
				case R::Ok: return S::Ok;
				case R::Invalid: return S::Invalid;
				case R::Denied: return S::Denied;
				case R::Unavailable: return S::Busy;
				case R::Unsupported: return S::NotFound;
			}
			return S::Failed;
		},
		// 単一要求の照合と再送禁止はManagerHttpRouterが担当する。送信時も管理世代・経路を検査する。
		[](void* context,const ManagerHttpPeer& p,std::uint32_t){ return p.connection && p.channel && p.usbManagement && static_cast<ManagerAccess*>(context)->admit(ManagerOperation::SupplementEntropy,{p.transport,false,false,false,false,p.generation}); },nullptr,nullptr};
}
}

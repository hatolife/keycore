#pragma once
#include <keycore/manager_http_ui.hpp>
#include <keycore/manager_owner_ui_generated.hpp>
namespace keycore {
// 所有者認証専用。信頼済みHTTPS以外には配信しない。
class ManagerHttpOwnerUi {
public:
	static constexpr bool OathEnabled=false;
	static ManagerUiResult render(const ManagerHttpRequest& request,const ManagerAccess& access,ManagerTransport transport,bool usbManagement,std::uint64_t channel,std::uint32_t generation,const char* csrf,char* output,std::size_t capacity,std::size_t& written,ManagerHttpView* tail=nullptr){
		return renderDocument(request,access,transport,usbManagement,channel,generation,csrf,output,capacity,written,tail,manager_owner_ui_detail::after,manager_owner_ui_detail::hash);
	}
	template<std::size_t N> static ManagerUiResult renderDocument(const ManagerHttpRequest& request,const ManagerAccess& access,ManagerTransport transport,bool usbManagement,std::uint64_t channel,std::uint32_t generation,const char* csrf,char* output,std::size_t capacity,std::size_t& written,ManagerHttpView* tail,const char (&after)[N],const char* hash){
		using R=ManagerUiResult;
		written=0; if(tail){ *tail={}; }
		if(access.mode()!=ManagerMode::Secure || transport!=ManagerTransport::VerifiedHttps || !usbManagement || !channel || !access.admit(ManagerOperation::OwnerAuthenticate,{transport,false,false,false,false,generation})){ return R::Denied; }
		if(request.post || !request.path.equals("/")){ return R::Unsupported; }
		if(request.body.size || !csrf || !output){ return R::Invalid; }
		for(std::size_t i=0;i<32;++i){ const char c=csrf[i]; if(!((c>='0' && c<='9') || (c>='a' && c<='f'))){ return R::Invalid; } }
		if(csrf[32]){ return R::Invalid; }
		static const char before[]=R"HTML(<!doctype html><html lang="ja"><head><meta charset="utf-8"><meta name="viewport" content="width=device-width, initial-scale=1"><meta name="keycore-csrf" content=")HTML";
		constexpr std::size_t bodySize=sizeof(before)-1+32+N-1;
		static_assert(bodySize<=ManagerHttpResponse::MaxStaticBody,"owner UI exceeds HTTP body limit");
		char header[ManagerHttpResponse::MaxHeader]; std::size_t headerSize=0;
		if(!ManagerHttpResponse::header(ManagerHttpStatus::Ok,bodySize,hash,header,sizeof(header),headerSize)){ return R::Invalid; }
		const std::size_t prefix=headerSize+sizeof(before)-1+32;
		if(capacity<(tail?prefix:headerSize+bodySize)){ return R::TooSmall; }
		std::memcpy(output,header,headerSize);
		std::memcpy(output+headerSize,before,sizeof(before)-1);
		std::memcpy(output+headerSize+sizeof(before)-1,csrf,32);
		if(tail){ *tail={after,N-1}; written=prefix; }
		else{ std::memcpy(output+prefix,after,N-1); written=headerSize+bodySize; }
		return R::Ok;
	}
};
}

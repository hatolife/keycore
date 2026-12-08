#pragma once
#include <keycore/manager_http_ui.hpp>
#include <keycore/manager_configuration_ui_generated.hpp>
namespace keycore {
// 設定編集評価用Basic構成専用。既定の読取り専用ページとSecureからは使用しない。
class ManagerHttpConfigurationUi {
public:
	static ManagerUiResult render(const ManagerHttpRequest& request,const ManagerAccess& access,ManagerTransport transport,bool usbManagement,std::uint64_t channel,std::uint32_t generation,const char* csrf,char* output,std::size_t capacity,std::size_t& written,ManagerHttpView* tail=nullptr){
		using R=ManagerUiResult;
		written=0; if(tail){ *tail={}; }
		if(access.mode()!=ManagerMode::Basic || transport!=ManagerTransport::Http || !usbManagement || !channel || !access.admit(ManagerOperation::PublicInfo,{transport,false,false,false,false,generation})){ return R::Denied; }
		if(request.post || !request.path.equals("/")){ return R::Unsupported; }
		if(request.body.size || !csrf || !output){ return R::Invalid; }
		for(std::size_t i=0;i<32;++i){ const char c=csrf[i]; if(!((c>='0' && c<='9') || (c>='a' && c<='f'))){ return R::Invalid; } }
		if(csrf[32]){ return R::Invalid; }
		static const char before[]=R"HTML(<!doctype html><html lang="ja"><head><meta charset="utf-8"><meta name="viewport" content="width=device-width, initial-scale=1"><meta name="keycore-csrf" content=")HTML";
		using namespace manager_configuration_ui_detail;
		constexpr std::size_t bodySize=sizeof(before)-1+32+sizeof(after)-1;
		static_assert(bodySize<=ManagerHttpResponse::MaxStaticBody,"configuration UI exceeds HTTP body limit");
		char header[ManagerHttpResponse::MaxHeader]; std::size_t headerSize=0;
		if(!ManagerHttpResponse::header(ManagerHttpStatus::Ok,bodySize,hash,header,sizeof(header),headerSize,styleHash)){ return R::Invalid; }
		const std::size_t prefix=headerSize+sizeof(before)-1+32;
		if(capacity<(tail?prefix:headerSize+bodySize)){ return R::TooSmall; }
		std::memcpy(output,header,headerSize);
		std::memcpy(output+headerSize,before,sizeof(before)-1);
		std::memcpy(output+headerSize+sizeof(before)-1,csrf,32);
		if(tail){ *tail={after,sizeof(after)-1}; written=prefix; }
		else{ std::memcpy(output+prefix,after,sizeof(after)-1); written=headerSize+bodySize; }
		return R::Ok;
	}
};
}

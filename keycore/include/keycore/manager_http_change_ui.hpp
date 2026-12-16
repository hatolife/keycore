#pragma once
#include <keycore/manager_http_owner_ui.hpp>
#include <keycore/manager_change_ui_generated.hpp>
namespace keycore {
// 評価用の明示構成。通常版・Basic・Pairedでは変更APIも画面も有効化しない。
class ManagerHttpChangeUi {
public:
	static constexpr bool OathEnabled=false,OwnerChangeEnabled=true;
	static ManagerUiResult render(const ManagerHttpRequest& request,const ManagerAccess& access,ManagerTransport transport,bool usbManagement,std::uint64_t channel,std::uint32_t generation,const char* csrf,char* output,std::size_t capacity,std::size_t& written,ManagerHttpView* tail=nullptr){
		return ManagerHttpOwnerUi::renderDocument(request,access,transport,usbManagement,channel,generation,csrf,output,capacity,written,tail,manager_change_ui_detail::after,manager_change_ui_detail::hash);
	}
};
}

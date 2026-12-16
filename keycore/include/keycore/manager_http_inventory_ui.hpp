#pragma once
#include <keycore/manager_http_owner_ui.hpp>
#include <keycore/manager_inventory_ui_generated.hpp>
#include <keycore/manager_full_ui_generated.hpp>
namespace keycore {
// 台帳単独と全機能評価構成を選択する。未選択経路は登録しない。
template<bool Full=false> class ManagerHttpInventoryUi {
public:
	static constexpr bool OathEnabled=Full,PasskeysEnabled=Full,InventoryEnabled=true,InventoryActionsEnabled=Full;
	static ManagerUiResult render(const ManagerHttpRequest& request,const ManagerAccess& access,ManagerTransport transport,bool usbManagement,std::uint64_t channel,std::uint32_t generation,const char* csrf,char* output,std::size_t capacity,std::size_t& written,ManagerHttpView* tail=nullptr){
		if(Full){ return ManagerHttpOwnerUi::renderDocument(request,access,transport,usbManagement,channel,generation,csrf,output,capacity,written,tail,manager_full_ui_detail::after,manager_full_ui_detail::hash); }
		return ManagerHttpOwnerUi::renderDocument(request,access,transport,usbManagement,channel,generation,csrf,output,capacity,written,tail,manager_inventory_ui_detail::after,manager_inventory_ui_detail::hash);
	}
};
}

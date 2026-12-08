#pragma once
#include <keycore/manager_http_owner_ui.hpp>
#include <keycore/manager_oath_ui_generated.hpp>
namespace keycore {
// OATH経路を明示的に構成したSecureページ専用。
class ManagerHttpOathUi {
public:
	static constexpr bool OathEnabled=true;
	static ManagerUiResult render(const ManagerHttpRequest& request,const ManagerAccess& access,ManagerTransport transport,bool usbManagement,std::uint64_t channel,std::uint32_t generation,const char* csrf,char* output,std::size_t capacity,std::size_t& written,ManagerHttpView* tail=nullptr){
		return ManagerHttpOwnerUi::renderDocument(request,access,transport,usbManagement,channel,generation,csrf,output,capacity,written,tail,manager_oath_ui_detail::after,manager_oath_ui_detail::hash);
	}
};
}

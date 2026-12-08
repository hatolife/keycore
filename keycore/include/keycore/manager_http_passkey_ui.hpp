#pragma once
#include <keycore/manager_http_owner_ui.hpp>
#include <keycore/manager_passkey_ui_generated.hpp>
#include <keycore/manager_oath_passkey_ui_generated.hpp>
namespace keycore {
// 明示的にパスキー経路を選択したSecureページ。OATHの同時選択も可能とする。
template<bool Oath=false> class ManagerHttpPasskeyUi {
public:
	static constexpr bool OathEnabled=Oath,PasskeysEnabled=true;
	static ManagerUiResult render(const ManagerHttpRequest& request,const ManagerAccess& access,ManagerTransport transport,bool usbManagement,std::uint64_t channel,std::uint32_t generation,const char* csrf,char* output,std::size_t capacity,std::size_t& written,ManagerHttpView* tail=nullptr){
		if(Oath){ return ManagerHttpOwnerUi::renderDocument(request,access,transport,usbManagement,channel,generation,csrf,output,capacity,written,tail,manager_oath_passkey_ui_detail::after,manager_oath_passkey_ui_detail::hash); }
		return ManagerHttpOwnerUi::renderDocument(request,access,transport,usbManagement,channel,generation,csrf,output,capacity,written,tail,manager_passkey_ui_detail::after,manager_passkey_ui_detail::hash);
	}
};
}

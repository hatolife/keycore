// 0122。実際の暗号ライブラリにリンクするが、I2Cや製品コマンドに接続しない。
#include "../keycore/auth/element/se050.hpp"
#include "arm_verifier_stubs.hpp"
namespace {
using namespace keycore;
struct Wire {
	bool (*authenticated)(const ElementIdentity&,const std::array<std::uint8_t,16>&);
	bool (*exchange)(const std::uint8_t*,std::size_t,std::uint8_t*,std::size_t,std::size_t&);
};
struct Authority {
	// 固定の試験要求のみ。独立カウンターは0129の結合試験で扱う。
	template<class Check,class Sign> bool assertion(const ElementRequest&,Check,Sign sign){ return sign(); }
	ElementInput (*input)();
	bool (*allows)(const ElementRequest&);
};
using Driver=Se050P256<Wire>;
using Service=FidoElement<Driver,Authority>;
static_assert(sizeof(Driver)+sizeof(Service)<=768,"review element service memory");
}
extern "C" bool keycore_probe_element(Driver& driver,Se050Capacity& capacity){ return driver.probe(capacity); }
extern "C" bool keycore_probe_create(Service& service,const ElementKey& key){ return service.beginGenerate(key,30000); }
extern "C" bool keycore_probe_assertion(Service& service,const ElementHandle& handle,
		const std::array<std::uint8_t,37>& data,const ElementHash& hash){
	return service.beginAssertion(handle,data,hash,30000);
}
extern "C" bool keycore_probe_delete(Service& service,const ElementHandle& handle){ return service.beginDelete(handle,30000); }
extern "C" keycore::ElementResult keycore_probe_poll(Service& service,ElementOutput& out){ return service.poll(out); }

// 0122。実際の暗号ライブラリにリンクするが、I2Cや製品コマンドに接続しない。
#include "../keycore/auth/element/se050.hpp"
#include <cerrno>
#include <sys/types.h>
// このリンク検査ではファイルと標準入出力を提供しない。
extern "C" int _close(int){ errno=ENOSYS; return -1; }
extern "C" off_t _lseek(int,off_t,int){ errno=ENOSYS; return -1; }
extern "C" ssize_t _read(int,void*,std::size_t){ errno=ENOSYS; return -1; }
extern "C" ssize_t _write(int,const void*,std::size_t){ errno=ENOSYS; return -1; }
namespace {
using namespace keycore;
struct Wire {
	bool (*authenticated)(const ElementIdentity&,const std::array<std::uint8_t,16>&);
	bool (*exchange)(const std::uint8_t*,std::size_t,std::uint8_t*,std::size_t,std::size_t&);
};
struct Authority {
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

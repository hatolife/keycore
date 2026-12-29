#include <se050_fg16.hpp>

// リンク検査専用。外から渡されたポインタや長さを使わず、mainからも呼ばない。
extern "C" bool keycore_se050_bus_probe(){
	keycore::Se050Fg16 port;
	using Bus=keycore::Se050Bus<keycore::Se050Fg16>;
	Bus bus(port);
	Bus::Buffer bytes;
	const auto session=bus.powerCycle();
	const bool ok=session && bus.receive(session,bytes,2) && bus.send(session,bytes.data(),2);
	bus.close(session);
	return ok;
}
int main(){ return 0; }
#ifdef KEYCORE_NXP_T1
#include <se050_t1.hpp>
extern "C" bool keycore_se050_t1_probe(){
	keycore::Se050Fg16 port;
	keycore::Se050T1Probe<keycore::Se050Fg16> probe(port);
	return probe.check({{3,6,0,0,2,0,1}});
}
#endif
#include <isolation_readback.hpp>
extern "C" keycore::rp2350::Isolation::Result keycore_isolation_probe(){
	return keycore::rp2350::inspectIsolation();
}

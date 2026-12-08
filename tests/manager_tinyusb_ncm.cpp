#include "manager_tinyusb_ncm.hpp"
#include <keycore/manager_write_coordinator.hpp>
#include <cstdlib>
#include <iostream>
using namespace keycore;
#define CHECK(x) do { if(!(x)){ std::cerr<<__LINE__<<": "<<#x<<'\n'; std::exit(1); } }while(false)
namespace { std::uint32_t usb=0; bool ready=false,writable=true; unsigned sends=0,renews=0; }
extern "C" std::uint32_t keycore_usb_generation(){ return usb; }
bool tud_ready(){ return ready; }
bool tud_network_can_xmit(std::uint16_t size){ CHECK(size>=14 && size<=1514); return writable; }
void tud_network_xmit(void* ref,std::uint16_t size){ CHECK(ref && size==64); ++sends; }
void tud_network_recv_renew(){ ++renews; }
void testEpoch(){
	ManagerTinyUsbNcmLink link; int ref=0;
	CHECK(!link.sample().ready && !link.canTransmit(64)); link.reset(); usb=1; ready=true;
	CHECK(!link.sample().ready); link.alternate(true); auto s=link.sample(); CHECK(s.ready && s.generation);
	CHECK(!link.canTransmit(13) && !link.canTransmit(1515)); writable=false; CHECK(!link.canTransmit(64)); writable=true;
	CHECK(!link.transmit(&ref,64) && link.canTransmit(64) && !link.transmit(&ref,63)); CHECK(!link.transmit(&ref,64));
	CHECK(link.canTransmit(64) && link.transmit(&ref,64) && sends==1); link.renew(); CHECK(renews==1);
	CHECK(link.canTransmit(64)); ++usb; CHECK(!link.transmit(&ref,64) && !link.sample().ready && sends==1); CHECK(link.sample().generation!=s.generation);
	link.renew(); CHECK(renews==1); link.alternate(false); link.alternate(true); CHECK(!link.sample().ready);
	link.reset(); link.alternate(true); CHECK(link.sample().ready); link.alternate(false); link.alternate(true); CHECK(!link.sample().ready);
	link.reset(); link.alternate(true); s=link.sample(); CHECK(s.ready); ready=false; CHECK(!link.sample().ready); ready=true; CHECK(!link.sample().ready);
	link.reset(); ready=false; CHECK(!link.sample().ready); link.alternate(true); ++usb; ready=true; CHECK(link.sample().ready);
	CHECK(link.canTransmit(64)); link.reset(); CHECK(!link.transmit(&ref,64)); link.alternate(true); CHECK(link.canTransmit(64) && link.transmit(&ref,64) && sends==2);
}
// pollを経ない再初期化では新しいリンクがreadyでも旧物理承認・書込み許可を使用しない。
void testControlEpoch(){
	ManagerTinyUsbNcmLink link; ManagerNcmSyncedEpoch control;
	ManagerAccess access({true,false,false}); ManagerOwnerSession owner(access); ManagerWriteCoordinator coordinator(access,owner);
	const auto sync=[&](){ if(control.sync(link.sample())){ coordinator.invalidate(); owner.lock(); access.stop(); } };
	const auto allowed=[&](){ return control.allows(link.sample()) && access.mode()==ManagerMode::Basic; };
	usb=1; ready=true; link.reset(); link.alternate(true);
	CHECK(!control.allows(link.sample())); sync(); CHECK(control.allows(link.sample()) && !allowed());
	CHECK(access.select(ManagerMode::Basic,true));
	ManagerWriteTarget target{}; CHECK(coordinator.reserveNew(ManagerWriteKind::Save,1,ManagerTransport::Http,10,target));
	CHECK(coordinator.physicalFor(target,1,10)); const auto write=coordinator.beginWrite(target,ManagerTransport::Http,10);
	CHECK(write && allowed() && coordinator.activeWritePermitted(10));
	link.reset(); link.alternate(true); CHECK(link.sample().ready && !allowed());
	// 外側同期後も古い書込みは復活せず、新しい物理入場が必要になる。
	sync(); CHECK(!allowed() && !coordinator.activeWritePermitted(11)); CHECK(coordinator.finishWrite(write));
	CHECK(access.select(ManagerMode::Basic,true) && allowed()); CHECK(coordinator.reserveNew(ManagerWriteKind::Apply,2,ManagerTransport::Http,12,target));
	link.alternate(false); CHECK(!allowed()); link.alternate(true); CHECK(!allowed()); sync();
	CHECK(!coordinator.reservationValid(target,13)); link.reset(); link.alternate(true); CHECK(!allowed()); sync();
	CHECK(!allowed() && access.select(ManagerMode::Basic,true) && allowed());
	++usb; CHECK(!allowed()); sync(); CHECK(!allowed() && access.mode()==ManagerMode::Restricted);
}
int main(){ testEpoch(); testControlEpoch(); std::cout<<"manager TinyUSB NCM link tests PASS\n"; }

#include <keycore/manager_recovery_device_id.hpp>
#include <cstdlib>
#include <functional>
#include <iostream>
using namespace keycore;
#define CHECK(x) do { if(!(x)){ std::cerr<<__LINE__<<": "<<#x<<'\n'; std::exit(1); } }while(false)
namespace {
struct Store {
	RecoveryDeviceIdState state=RecoveryDeviceIdState::Ready;
	unsigned reads=0;
	std::function<void()> onRead;
	RecoveryDeviceIdState read(RecoveryDeviceId& out){ ++reads; out.bytes[0]=17; if(onRead){ onRead(); } return state; }
};
void testReader(){
	ManagerAccess access({true,true,true}),other({true,true,true}); ManagerOwnerSession owner(access),otherOwner(other); Store store; RecoveryDeviceId id;
	std::uint32_t now=1; bool permitted=true; ManagerHttpPeer peer{7,access.generation(),ManagerTransport::VerifiedHttps,true,11};
	auto clock=[&](){ return now; };
	auto permit=[&](const ManagerHttpPeer& p){ return permitted && p.channel==7 && p.connection==11; };
	auto read=[&](){ return readRecoveryDeviceIdForInventory(id,access,owner,peer,store,clock,permit); };
	auto login=[&](){ const auto session=owner.beginLogin(7,ManagerTransport::VerifiedHttps,++now); CHECK(session && owner.complete(7,session,true,++now)); };
	CHECK(!read() && !store.reads && !id.valid());
	CHECK(access.select(ManagerMode::Basic,true)); peer.generation=access.generation(); CHECK(!read() && !store.reads);
	CHECK(access.select(ManagerMode::Secure,true)); peer.generation=access.generation(); CHECK(!read() && !store.reads);
	login(); CHECK(read() && store.reads==1 && id.bytes[0]==17);
	CHECK(other.select(ManagerMode::Secure,true)); const auto otherSession=otherOwner.beginLogin(7,ManagerTransport::VerifiedHttps,now); CHECK(otherSession && otherOwner.complete(7,otherSession,true,now));
	CHECK(!readRecoveryDeviceIdForInventory(id,access,otherOwner,peer,store,clock,permit) && store.reads==1 && !id.valid());
	peer.transport=ManagerTransport::Http; CHECK(!read()); peer.transport=ManagerTransport::VerifiedHttps;
	peer.usbManagement=false; CHECK(!read()); peer.usbManagement=true;
	peer.channel=8; CHECK(!read()); peer.channel=7;
	peer.connection=0; CHECK(!read()); peer.connection=12; CHECK(!read()); peer.connection=11;
	--peer.generation; CHECK(!read()); ++peer.generation;
	permitted=false; CHECK(!read()); permitted=true; CHECK(store.reads==1);
	store.state=RecoveryDeviceIdState::Invalid; CHECK(!read() && !id.valid()); store.state=RecoveryDeviceIdState::Ready;
	store.onRead=[&](){ permitted=false; }; CHECK(!read() && !id.valid()); permitted=true;
	store.onRead=[&](){ owner.lock(); login(); }; CHECK(!read() && !id.valid());
	store.onRead=[&](){ access.stop(); }; CHECK(!read() && !id.valid());
	CHECK(access.select(ManagerMode::Secure,true)); peer.generation=access.generation(); login();
	store.onRead=[&](){ now+=300000; }; CHECK(!read() && !id.valid());
	store.onRead={}; login(); CHECK(read() && id.bytes[0]==17);
	owner.channelClosed(7); CHECK(!read() && !id.valid());
	CHECK(access.select(ManagerMode::Paired,true)); peer.generation=access.generation(); peer.transport=ManagerTransport::PairedEncrypted; CHECK(!read());
}
}
int main(){ testReader(); std::cout<<"Manager recovery device ID PASS\n"; }

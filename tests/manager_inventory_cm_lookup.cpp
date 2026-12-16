#include <manager_inventory_cm_lookup.hpp>
#include <cstdlib>
#include <iostream>
#include <string>
using namespace keycore;
#define CHECK(x) do { if(!(x)){ std::cerr<<__LINE__<<": "<<#x<<'\n'; std::exit(1); } }while(false)
ManagerPasskeyText str(const char* s){ ManagerPasskeyText t; t.size=static_cast<std::uint16_t>(std::strlen(s)); std::memcpy(t.data,s,t.size); return t; }
void testLookup(){
	// Pythonの0032照合ベクトルと同じ台帳を用いる。
	const std::string original=R"({"version":1,"inventory":{"version":1,"items":[{"id":"11111111111111111111111111111111","kind":"fido2-discoverable","device":"local-1","service":"Example","rp_id":"example.invalid","account":"same","comment":"","source":"device","presence":"present","pin_configured":null,"recovery":"pending","times":{"created_at":null,"registered_at":null,"first_seen_at":null,"last_verified_at":null,"replaced_at":null,"deleted_at":null,"last_used_at":null}}]},"bindings":{"10a33f064024879885c4b08fb2763a8d375be251aaa5987d9e61cb80a3415dd2":"11111111111111111111111111111111"},"key_check":"ea7d1e56801c57f726901ad9818bfd706be4f6beb5a2536a33d1d0905805be57"})";
	using R=InventoryCmLookupResult;
	SecretBuffer<32> key; std::memset(key.data(),'k',32); SecretBuffer<33> id; std::array<std::uint8_t,32> device{}; device.fill('d');
	const std::uint8_t credential[]="credential",user[]="user",other[]="other";
	ManagerCmRecord row; row.display.rp=str("example.invalid"); row.display.service=str("Example"); row.display.account=str("same"); row.credential=credential; row.credentialSize=sizeof(credential)-1; row.user=user; row.userSize=sizeof(user)-1;
	auto name=str("local-1"); auto doc=original;
	auto lookup=[&](){ const auto r=resolveInventoryCm(id,reinterpret_cast<const std::uint8_t*>(doc.data()),doc.size(),key,device,name,row); if(r!=R::Match){ for(std::size_t i=0;i<id.size();++i){ CHECK(id.data()[i]==0); } } return r; };
	CHECK(lookup()==R::Match && std::strcmp(reinterpret_cast<const char*>(id.data()),"11111111111111111111111111111111")==0);
	++device[0]; CHECK(lookup()==R::Missing); --device[0]; row.credential=other; row.credentialSize=sizeof(other)-1; CHECK(lookup()==R::Missing); row.credential=credential; row.credentialSize=sizeof(credential)-1;
	row.user=other; row.userSize=sizeof(other)-1; CHECK(lookup()==R::Missing); row.user=user; row.userSize=sizeof(user)-1;
	row.display.account=str("changed"); CHECK(lookup()==R::Invalid); row.display.account=str("same"); name=str("other-device"); CHECK(lookup()==R::Invalid); name=str("local-1");
	++key.data()[0]; CHECK(lookup()==R::Invalid); --key.data()[0];
	doc.replace(doc.find("\"present\""),9,"\"removed\""); CHECK(lookup()==R::Invalid); doc=original;
	doc.replace(doc.find("local-1"),7,"local\\\"1"); name=str("local\"1"); CHECK(lookup()==R::Match); name=str("local-1"); doc=original;
	doc.pop_back(); CHECK(lookup()==R::Invalid);
	doc=original; row.credentialSize=0; CHECK(lookup()==R::Invalid); row.credentialSize=sizeof(credential)-1;
	CHECK(lookup()==R::Match);
	RecoveryDeviceId recovery; CHECK(decodeRecoveryDeviceId(recovery,"kc1-00112233445566778899aabbccddeeff",36));
	auto lookupV4=[&](){ const auto r=resolveInventoryCmWithRecoveryDevice(id,reinterpret_cast<const std::uint8_t*>(doc.data()),doc.size(),key,device,recovery,name,row); if(r!=R::Match){ for(std::size_t i=0;i<id.size();++i){ CHECK(id.data()[i]==0); } } return r; };
	CHECK(lookupV4()==R::Unassociated);
	doc.replace(doc.find("\"inventory\":{\"version\":1"),std::strlen("\"inventory\":{\"version\":1"),"\"inventory\":{\"version\":4");
	doc.insert(doc.find("}]},\"bindings\""),",\"display_label\":\"\"");
	doc.insert(doc.find("]},\"bindings\"")+1,",\"replacements\":{},\"device_ids\":{}");
	CHECK(lookup()==R::Invalid && lookupV4()==R::Unassociated);
	name=str("renamed"); CHECK(lookupV4()==R::Invalid); name=str("local-1");
	doc.insert(doc.find("\"device_ids\":{}")+std::strlen("\"device_ids\":{"),"\"11111111111111111111111111111111\":\"kc1-00112233445566778899aabbccddeeff\"");
	CHECK(lookupV4()==R::Match && lookup()==R::Invalid);
	name=str("renamed"); CHECK(lookupV4()==R::Match);
	++recovery.bytes[0]; CHECK(lookupV4()==R::Invalid); --recovery.bytes[0];
	++device[0]; CHECK(lookupV4()==R::Missing); --device[0];
	row.display.account=str("changed"); CHECK(lookupV4()==R::Invalid); row.display.account=str("same");
	++key.data()[0]; CHECK(lookupV4()==R::Invalid); --key.data()[0];
	CHECK(lookupV4()==R::Match);
	recovery={}; CHECK(lookupV4()==R::Invalid);
}
int main(){ testLookup(); std::cout<<"inventory CM lookup PASS\n"; }

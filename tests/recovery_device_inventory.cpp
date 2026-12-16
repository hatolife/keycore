#include "manager_inventory_schema.hpp"
#include "manager_inventory_association.hpp"
#include <cstdlib>
#include <iostream>
#include <string>
using namespace keycore;
#define CHECK(x) do { if(!(x)){ std::cerr<<__LINE__<<": "<<#x<<'\n'; std::exit(1); } }while(false)
namespace {
const char* a="11111111111111111111111111111111";
const char* b="22222222222222222222222222222222";
const char* c="33333333333333333333333333333333";
const char* id="kc1-00112233445566778899aabbccddeeff";
const char* other="kc1-00112233445566778899aabbccddee00";
std::string quote(const char* s){ return std::string("\"")+s+"\""; }
std::string pair(const char* k,const char* v){ return quote(k)+":"+quote(v); }
std::string record(const char* i,bool label){ return "{\"id\":"+quote(i)+R"KC(,"kind":"u2f","device":"same","service":"Example","rp_id":"example.invalid","account":"test","comment":"","source":"device","presence":"present","pin_configured":null,"recovery":"pending","times":{"created_at":null,"registered_at":null,"first_seen_at":null,"last_verified_at":null,"replaced_at":null,"deleted_at":null,"last_used_at":null})KC"+(label?",\"display_label\":\"\"":"")+"}"; }
std::string doc(char version,const std::string& mapping="{}",const std::string& links="{}"){
	std::string s="{\"version\":1,\"inventory\":{\"version\":"; s+=version; s+=",\"items\":["+record(a,version!='1')+","+record(b,version!='1')+"]";
	if(version=='3'||version=='4'){ s+=",\"replacements\":"+links; }
	if(version=='4'){ s+=",\"device_ids\":"+mapping; }
	return s+"},\"bindings\":{},\"key_check\":null}";
}
const std::uint8_t* ptr(const std::string& s){ return reinterpret_cast<const std::uint8_t*>(s.data()); }
std::string replace(std::string s,const std::string& from,const std::string& to){ auto p=s.find(from); CHECK(p!=std::string::npos); s.replace(p,from.size(),to); return s; }
void testSchema(){
	InventoryMetadataValidator legacy(a), eval(a,true);
	auto valid=[&](const std::string& s){ return eval.valid(ptr(s),s.size()); };
	for(char v:{'1','2','3'}){ const auto s=doc(v); CHECK(valid(s) && legacy.valid(ptr(s),s.size())); }
	const auto good=doc('4',"{"+pair(a,id)+","+pair(b,id)+"}","{"+pair(a,b)+"}");
	CHECK(valid(good) && !legacy.valid(ptr(good),good.size()) && valid(doc('4')));
	for(const auto& bad:{doc('4',"[]"),doc('4',"null"),doc('4',"{"+pair(c,id)+"}"),doc('4',"{"+pair(a,"kc1-00000000000000000000000000000000")+"}"),doc('4',"{"+pair(a,"kc1-00112233445566778899AABBCCDDEEFF")+"}"),doc('4',"{"+pair(a,"kc2-00112233445566778899aabbccddeeff")+"}"),doc('4',"{"+pair(a,id)+","+pair(a,other)+"}"),doc('4',"{"+quote(a)+":null}"),replace(good,"\"device_ids\":","\"unknown\":"),replace(good,"\"version\":4","\"version\":3"),doc('4',"{}","{"+pair(a,b)+","+pair(b,a)+"}")}){ CHECK(!valid(bad)); }
	for(std::size_t n=0;n<good.size();++n){ CHECK(!eval.valid(ptr(good),n)); }
}
void testAssociation(){
	using namespace inventory_schema_detail;
	using R=DeviceAssociation;
	RecoveryDeviceId current,wrong; CHECK(decodeRecoveryDeviceId(current,id,36) && decodeRecoveryDeviceId(wrong,other,36));
	auto match=[&](const std::string& s,const char* target,const RecoveryDeviceId& device){
		Document d(ptr(s),s.size()); CHECK(d.read() && schema(d,true));
		const auto inv=d.get(1,"inventory"),items=d.get(inv,"items");
		for(unsigned i=items+1;i<d.next(items);i=d.next(i)){ if(d.literal(d.get(i,"id"),target)){ return recoveryDeviceAssociation(d,inv,i,device); } }
		return recoveryDeviceAssociation(d,inv,0,device);
	};
	const auto s=doc('4',"{"+pair(a,id)+"}");
	CHECK(match(s,a,current)==R::Match && match(s,a,wrong)==R::Invalid);
	CHECK(match(s,b,current)==R::Missing && match(s,c,current)==R::Invalid && match(s,a,{})==R::Invalid);
	CHECK(match(replace(s,"\"device\":\"same\"","\"device\":\"renamed\""),a,current)==R::Match);
	for(char v:{'1','2','3'}){ CHECK(match(doc(v),a,current)==R::Missing); }
}
void testOverlay(){
	using namespace recovery_inventory_detail;
	RecoveryDeviceId recovery; CHECK(decodeRecoveryDeviceId(recovery,id,36));
	Id selected{}; std::memcpy(selected.data(),a,32);
	InventoryMetadataValidator valid(nullptr,true); std::size_t size=0;
	for(char v:{'1','2','3','4'}){
		const auto prior=std::string("{")+pair(b,other)+"}",links="{"+pair(a,b)+"}";
		const auto input=replace(doc(v,prior,links),"\"u2f\"","\"fido2-discoverable\"");
		SecretBuffer<64> small; SecretBuffer<4096> output,again;
		CHECK(!associate(small,size,ptr(input),input.size(),selected,recovery) && !size);
		CHECK(associate(output,size,ptr(input),input.size(),selected,recovery) && valid.valid(output.data(),size));
		const auto joined="{"+(v=='4'?pair(b,other)+",":"")+pair(a,id)+"}";
		const auto expected=replace(doc('4',joined,v>='3'?links:"{}"),"\"u2f\"","\"fido2-discoverable\"");
		CHECK(size==expected.size() && !std::memcmp(output.data(),expected.data(),size));
		CHECK(!associate(again,size,ptr(expected),expected.size(),selected,recovery) && !size);
		for(const auto& bad:{doc(v),replace(input,"\"device\",\"presence\"","\"user\",\"presence\""),replace(input,"\"present\"","\"removed\"")}){
			CHECK(!associate(output,size,ptr(bad),bad.size(),selected,recovery) && !size);
		}
	}
}
void testEdit(){
	InventoryMetadataValidator eval(a,true),legacy(a);
	const auto before=doc('4',"{"+pair(a,id)+"}","{"+pair(a,b)+"}");
	auto transition=[&](const std::string& s){ return eval.transition(ptr(before),before.size(),ptr(s),s.size()); };
	const auto after=replace(before,"\"comment\":\"\"","\"comment\":\"note\""); CHECK(transition(after));
	CHECK(!legacy.transition(ptr(before),before.size(),ptr(after),after.size()));
	for(const auto& bad:{replace(after,id,other),doc('4'),doc('4',"{"+pair(a,id)+","+pair(b,other)+"}"),doc('3'),replace(after,"\"device\":\"same\"","\"device\":\"changed\""),replace(after,pair(a,b),pair(b,a))}){ CHECK(!transition(bad)); }
	SecretBuffer<4096> out; std::size_t n=0; const std::string note="note";
	CHECK(eval.plan(out,n,ptr(before),before.size(),ptr(note),note.size(),nullptr,0));
	CHECK(n==after.size() && std::memcmp(out.data(),after.data(),n)==0);
	CHECK(!legacy.plan(out,n,ptr(before),before.size(),ptr(note),note.size(),nullptr,0) && !n);
}
}
int main(){ testSchema(); testAssociation(); testOverlay(); testEdit(); std::cout<<"Recovery device inventory C++ PASS\n"; }

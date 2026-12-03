#include "manager_inventory_schema.hpp"
#include <cstdlib>
#include <iostream>
#include <string>
using namespace keycore;
#define CHECK(x) do { if(!(x)){ std::cerr<<__LINE__<<": "<<#x<<'\n'; std::exit(1); } }while(false)
namespace {
const std::string old=u8R"KC({"version":1,"inventory":{"version":1,"items":[{"id":"11111111111111111111111111111111","kind":"fido2-discoverable","device":"個体","service":"Example","rp_id":"example.invalid","account":"same","comment":"メモ\"\\","source":"device","presence":"present","pin_configured":null,"recovery":"pending","times":{"created_at":{"value":"2024-02-29","precision":"day","source":"user","confidence":"reported"},"registered_at":null,"first_seen_at":null,"last_verified_at":null,"replaced_at":null,"deleted_at":null,"last_used_at":null}}]},"bindings":{"aaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaa":"11111111111111111111111111111111"},"key_check":"bbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbb"})KC";
const std::string updated=u8R"KC({"version":1,"inventory":{"version":2,"items":[{"id":"11111111111111111111111111111111","kind":"fido2-discoverable","device":"個体","service":"Example","rp_id":"example.invalid","account":"same","comment":"変更","source":"device","presence":"present","pin_configured":null,"recovery":"pending","times":{"created_at":{"value":"2024-02-29","precision":"day","source":"user","confidence":"reported"},"registered_at":null,"first_seen_at":null,"last_verified_at":null,"replaced_at":null,"deleted_at":null,"last_used_at":null},"display_label":"ラベル"}]},"bindings":{"aaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaa":"11111111111111111111111111111111"},"key_check":"bbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbb"})KC";
const std::string v3=u8R"KC({"version":1,"inventory":{"version":3,"items":[{"id":"11111111111111111111111111111111","kind":"fido2-discoverable","device":"個体","service":"Example","rp_id":"example.invalid","account":"same","comment":"メモ\"\\","source":"device","presence":"present","pin_configured":null,"recovery":"pending","times":{"created_at":{"value":"2024-02-29","precision":"day","source":"user","confidence":"reported"},"registered_at":null,"first_seen_at":null,"last_verified_at":null,"replaced_at":null,"deleted_at":null,"last_used_at":null},"display_label":""},{"id":"22222222222222222222222222222222","kind":"u2f","device":"old","service":"Example","rp_id":"example.invalid","account":"same","comment":"メモ\"\\","source":"user","presence":"unknown","pin_configured":null,"recovery":"pending","times":{"created_at":{"value":"2024-02-29","precision":"day","source":"user","confidence":"reported"},"registered_at":null,"first_seen_at":null,"last_verified_at":null,"replaced_at":null,"deleted_at":null,"last_used_at":null},"display_label":"旧"}],"replacements":{"22222222222222222222222222222222":"11111111111111111111111111111111"}},"bindings":{"aaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaa":"11111111111111111111111111111111"},"key_check":"bbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbb"})KC";
const std::uint8_t* ptr(const std::string& text){ return reinterpret_cast<const std::uint8_t*>(text.data()); }
std::string replace(std::string value,const std::string& from,const std::string& to){ const auto pos=value.find(from); CHECK(pos!=std::string::npos); value.replace(pos,from.size(),to); return value; }
void testDocument(){
	InventoryMetadataValidator validator("11111111111111111111111111111111");
	InventoryMetadataValidator other("22222222222222222222222222222222");
	auto valid=[&](const std::string& text){ return validator.valid(ptr(text),text.size()); };
	auto transition=[&](const std::string& a,const std::string& b){ return validator.transition(ptr(a),a.size(),ptr(b),b.size()); };
	CHECK(valid(old) && valid(updated) && valid(v3));
	CHECK(transition(old,updated) && transition(updated,updated));
	const auto changed=replace(v3,u8"旧",u8"新");
	CHECK(other.transition(ptr(v3),v3.size(),ptr(changed),changed.size()) && !transition(v3,changed));
	CHECK(!transition(updated,old) && !transition(old,v3));
	for(std::size_t n=0;n<updated.size();++n){ CHECK(!validator.valid(ptr(updated),n)); }
	CHECK(!validator.valid(nullptr,updated.size()) && valid(updated+" ") && !valid(std::string(4097,' ')));
	for(const auto& bad:{replace(old,"\"version\":1","\"version\":1,\"version\":1"),replace(old,"2024-02-29","2023-02-29"),replace(old,"\"pin_configured\":null","\"pin_configured\":true"),replace(old,"\"source\":\"device\"","\"source\":\"user\""),replace(old,"\"comment\":","\"secret\":"),replace(old,std::string(64,'b'),std::string(64,'B')),replace(old,u8"個体",u8"　"),replace(old,u8"個体",std::string("\xc0\x80",2)),replace(old,u8"個体",std::string("\xed\xa0\x80",3)),replace(old,u8"個体",std::string("\xf4\x90\x80\x80",4)),replace(old,u8"個体","\\u0041")}){ CHECK(!valid(bad)); }
	for(const auto& bad:{replace(updated,"example.invalid","other.invalid"),replace(updated,"\"account\":\"same\"","\"account\":\"other\""),replace(updated,"\"recovery\":\"pending\"","\"recovery\":\"registered\""),replace(updated,"2024-02-29","2024-02-28"),replace(updated,std::string(64,'a'),std::string(64,'c')),replace(updated,std::string(64,'b'),std::string(64,'c'))}){ CHECK(valid(bad) && !transition(old,bad)); }
	CHECK(!transition(old,replace(updated,u8"ラベル","")));
	CHECK(!transition(v3,replace(replace(v3,u8"旧",u8"新"),u8"メモ",u8"変更")));
	CHECK(!valid(replace(v3,std::string("\"")+std::string(32,'2')+"\":\""+std::string(32,'1')+"\"",std::string("\"")+std::string(32,'2')+"\":\""+std::string(32,'2')+"\"")));
	const std::string empty=R"({"version":1,"inventory":{"version":1,"items":[]},"bindings":{},"key_check":null})";
	CHECK(valid(empty) && !transition(empty,empty));
	CHECK(!valid(replace(empty,"null",std::string("\"")+std::string(64,'a')+"\"")));
	SecretBuffer<4096> out; std::size_t size=0; const std::string comment=u8"変更", label=u8"ラベル";
	CHECK(validator.plan(out,size,ptr(old),old.size(),ptr(comment),comment.size(),ptr(label),label.size()));
	CHECK(size==updated.size() && !std::memcmp(out.data(),updated.data(),size));
}
}
int main(){ testDocument(); }

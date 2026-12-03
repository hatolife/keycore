#include <manager_inventory_binding.hpp>
#include <cstdlib>
#include <cstring>
#include <iostream>
using namespace keycore;
#define CHECK(x) do { if(!(x)){ std::cerr<<__LINE__<<": "<<#x<<'\n'; std::exit(1); } }while(false)
bool hex(const SecretBuffer<32>& value,const char* expected){
	const char digits[]="0123456789abcdef";
	for(std::size_t i=0;i<32;++i){ if(digits[value.data()[i]>>4]!=expected[2*i] || digits[value.data()[i]&15]!=expected[2*i+1]){ return false; } }
	return true;
}
bool zero(const SecretBuffer<32>& b){ return std::all_of(b.data(),b.data()+32,[](std::uint8_t v){ return v==0; }); }
void testBinding(){
	SecretBuffer<32> dek,key,out,derived; std::memset(dek.data(),0x11,32); std::memset(key.data(),'k',32);
	std::array<std::uint8_t,16> vault{}; vault.fill(7); std::array<std::uint8_t,32> device{}; device.fill('d');
	const std::uint8_t rp[]="example.invalid", credential[]="credential", user[]="user";
	CHECK(deriveInventoryBindingKey(derived,dek,vault));
	CHECK(hex(derived,"87da76432196abf608f15aea16d4dfaff444a9aa5c97a4b3e862a692a34700fa"));
	CHECK(!deriveInventoryBindingKey(dek,dek,vault) && dek.data()[0]==0x11);
	++vault[0]; CHECK(deriveInventoryBindingKey(out,dek,vault) && std::memcmp(out.data(),derived.data(),32)); vault.fill(0);
	CHECK(!deriveInventoryBindingKey(out,dek,vault) && zero(out));
	CHECK(inventoryBindingKeyCheck(out,key) && hex(out,"ea7d1e56801c57f726901ad9818bfd706be4f6beb5a2536a33d1d0905805be57"));
	auto tag=[&](){ return inventoryBindingTag(out,key,device,rp,sizeof(rp)-1,credential,sizeof(credential)-1,user,sizeof(user)-1); };
	CHECK(tag() && hex(out,"10a33f064024879885c4b08fb2763a8d375be251aaa5987d9e61cb80a3415dd2"));
	++device[0]; CHECK(tag() && !hex(out,"10a33f064024879885c4b08fb2763a8d375be251aaa5987d9e61cb80a3415dd2"));
	CHECK(!inventoryBindingTag(out,key,device,rp,0,credential,sizeof(credential)-1,user,sizeof(user)-1) && zero(out));
	CHECK(!inventoryBindingTag(out,key,device,rp,sizeof(rp)-1,credential,4097,user,sizeof(user)-1) && zero(out));
	CHECK(!inventoryBindingTag(out,key,device,rp,sizeof(rp)-1,credential,sizeof(credential)-1,nullptr,1) && zero(out));
	device.fill(0); CHECK(!tag() && zero(out)); device.fill('d');
	CHECK(!inventoryBindingKeyCheck(key,key) && key.data()[0]=='k');
	CHECK(!inventoryBindingTag(key,key,device,rp,sizeof(rp)-1,credential,sizeof(credential)-1,user,sizeof(user)-1) && key.data()[0]=='k');
	key.clear(); CHECK(!tag() && zero(out)); CHECK(!inventoryBindingKeyCheck(out,key) && zero(out));
}
int main(){ testBinding(); std::cout<<"inventory binding PASS\n"; }

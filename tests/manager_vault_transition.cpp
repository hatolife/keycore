#include "manager_vault_transition.hpp"
#include "manager_vault_mbedtls.hpp"
#include <cstdlib>
#include <iostream>
using namespace keycore;
#define CHECK(x) do { if(!(x)){ std::cerr<<__LINE__<<": "<<#x<<'\n'; std::exit(1); } }while(false)
using Images=VaultTransitionImages<32>;
struct Rng {
	unsigned next=1, calls=0, fail=0;
	bool operator()(std::uint8_t* out,std::size_t n){ if(++calls==fail){ return false; } for(std::size_t i=0;i<n;++i){ out[i]=static_cast<std::uint8_t>(next++); } return true; }
};
void fill(SecretBuffer<32>& b,std::uint8_t v){ std::fill_n(b.data(),b.size(),v); }
bool same(const Images& a,const Images& b){ return a.slots==b.slots && a.data.bytes==b.data.bytes; }
void testTransition(){
	VaultBinding owner; owner.vault.fill(9); owner.generation=1; VaultDataBinding data{owner.vault,7,1};
	const std::array<VaultSnapshotSpec,2> specs{{{1,3},{4,4}}}; const VaultSnapshot<32,2> format(specs);
	const std::uint8_t a[]={1,2,3},b[]={4,5,6,7}; const VaultSnapshot<32,2>::Records records{{{1,a,sizeof(a)},{4,b,sizeof(b)}}};
	SecretBuffer<32> oldKey,newKey,token,nextToken,oldDek,newDek,recoveryKey,plain,expected; fill(oldKey,0x41); fill(newKey,0x42);
	VaultMbedTlsAead aead; Rng rng; auto yes=[](){ return true; }; Images current,next;
	CHECK(prepareInitialVaultImages(current,token,owner,data,oldKey,format,records,aead,rng,yes));
	VaultKeySlots slots; CHECK(decodeVaultSlots(slots,owner,current.slots.data(),current.slots.size()));
	CHECK(unwrapVaultKey(oldDek,slots.owner,owner,oldKey,aead)); CHECK(deriveRecoveryWrappingKey(token,recoveryKey)); CHECK(unwrapVaultKey(plain,slots.recovery,vault_recovery_detail::recoveryBinding(owner),recoveryKey,aead) && vault_transition_detail::equal(plain,oldDek));
	CHECK(format.encode(expected,records) && openVaultData(plain,data,oldDek,current.data.bytes.data(),current.data.bytes.size(),aead) && vault_transition_detail::equal(plain,expected));
	const auto before=current;
	// この試験の2レコードはDEKに依存する内部情報を持たない。
	auto independent=[](SecretBuffer<32>&,const SecretBuffer<32>&,const SecretBuffer<32>&){ return true; };
	CHECK(prepareVaultRekeyImages(next,nextToken,current,owner,data,oldKey,newKey,format,aead,rng,independent,yes) && same(current,before));
	CHECK(!vault_transition_detail::equal(token,nextToken)); auto nextOwner=owner; auto nextData=data; ++nextOwner.generation; ++nextData.generation;
	CHECK(decodeVaultSlots(slots,nextOwner,next.slots.data(),next.slots.size()));
	CHECK(!unwrapVaultKey(newDek,slots.owner,nextOwner,oldKey,aead)); CHECK(unwrapVaultKey(newDek,slots.owner,nextOwner,newKey,aead) && !vault_transition_detail::equal(newDek,oldDek));
	CHECK(!unwrapVaultKey(plain,slots.recovery,vault_recovery_detail::recoveryBinding(nextOwner),recoveryKey,aead)); CHECK(deriveRecoveryWrappingKey(nextToken,recoveryKey) && unwrapVaultKey(plain,slots.recovery,vault_recovery_detail::recoveryBinding(nextOwner),recoveryKey,aead) && vault_transition_detail::equal(plain,newDek));
	CHECK(!openVaultData(plain,nextData,oldDek,next.data.bytes.data(),next.data.bytes.size(),aead)); CHECK(openVaultData(plain,nextData,newDek,next.data.bytes.data(),next.data.bytes.size(),aead) && vault_transition_detail::equal(plain,expected));
	CHECK(!openVaultData(plain,data,newDek,current.data.bytes.data(),current.data.bytes.size(),aead));
	const auto candidate=next;
	auto checkFailure=[&](){ CHECK(same(next,candidate) && same(current,before) && !vault_wrap_detail::nonzero(nextToken)); };
	for(unsigned fail=1;fail<=5;++fail){ Rng broken; broken.next=90; broken.fail=fail; fill(nextToken,7); CHECK(!prepareVaultRekeyImages(next,nextToken,current,owner,data,oldKey,newKey,format,aead,broken,independent,yes)); checkFailure(); }
	for(unsigned stop=1;stop<=6;++stop){ unsigned calls=0; fill(nextToken,7); CHECK(!prepareVaultRekeyImages(next,nextToken,current,owner,data,oldKey,newKey,format,aead,rng,independent,[&](){ return ++calls<stop; })); checkFailure(); }
	fill(nextToken,7); CHECK(!prepareVaultRekeyImages(next,nextToken,current,owner,data,newKey,oldKey,format,aead,rng,independent,yes)); checkFailure();
	fill(nextToken,7); CHECK(!prepareVaultRekeyImages(next,nextToken,current,owner,data,oldKey,oldKey,format,aead,rng,independent,yes)); checkFailure();
	for(std::size_t i=0;i<current.data.bytes.size();++i){ auto bad=current; bad.data.bytes[i]^=1; CHECK(!prepareVaultRekeyImages(next,nextToken,bad,owner,data,oldKey,newKey,format,aead,rng,independent,yes)); checkFailure(); }
	// 移行方針の拒否や不正な内部形式を再暗号化しない。
	CHECK(!prepareVaultRekeyImages(next,nextToken,current,owner,data,oldKey,newKey,format,aead,rng,[](SecretBuffer<32>&,const SecretBuffer<32>&,const SecretBuffer<32>&){ return false; },yes)); checkFailure();
	CHECK(!prepareVaultRekeyImages(next,nextToken,current,owner,data,oldKey,newKey,format,aead,rng,[](SecretBuffer<32>& p,const SecretBuffer<32>&,const SecretBuffer<32>&){ p.data()[0]=0; return true; },yes)); checkFailure();
	// 世代差替え、他保存庫への移行、上限超過は許可しない。
	CHECK(!prepareVaultRekeyImages(next,nextToken,current,owner,nextData,oldKey,newKey,format,aead,rng,independent,yes)); checkFailure();
	auto wrong=data; wrong.vault[0]^=1; CHECK(!prepareVaultRekeyImages(next,nextToken,current,owner,wrong,oldKey,newKey,format,aead,rng,independent,yes)); checkFailure();
	wrong=data; wrong.generation=0xffffffffu; CHECK(!prepareVaultRekeyImages(next,nextToken,current,owner,wrong,oldKey,newKey,format,aead,rng,independent,yes)); checkFailure();
}
int main(){ testTransition(); std::cout<<"manager vault transition PASS\n"; }

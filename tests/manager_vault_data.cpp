#include <manager_vault_snapshot_journal.hpp>
#ifdef KEYCORE_VAULT_TEST_MBEDTLS
#include <manager_vault_mbedtls.hpp>
#else
#include <openssl/evp.h>
#endif
#include <cstdlib>
#include <cstring>
#include <iostream>
using namespace keycore;
#define CHECK(x) do { if(!(x)){ std::cerr<<__LINE__<<": "<<#x<<'\n'; std::exit(1); } }while(false)
#ifdef KEYCORE_VAULT_TEST_MBEDTLS
using Aead=VaultMbedTlsAead;
#else
// 独立したホスト用AES-GCM実装。
class Aead {
	struct Context { EVP_CIPHER_CTX* ctx=EVP_CIPHER_CTX_new(); ~Context(){ EVP_CIPHER_CTX_free(ctx); } };
public:
	bool seal(const std::uint8_t* key,const std::uint8_t* nonce,const std::uint8_t* aad,std::size_t size,const std::uint8_t* in,std::size_t length,std::uint8_t* out,std::uint8_t* tag){
		Context c; int n=0,m=0; std::uint8_t tail[16]{};
		return c.ctx && EVP_EncryptInit_ex(c.ctx,EVP_aes_256_gcm(),nullptr,key,nonce)==1 && EVP_EncryptUpdate(c.ctx,nullptr,&n,aad,static_cast<int>(size))==1 && EVP_EncryptUpdate(c.ctx,out,&n,in,static_cast<int>(length))==1 && n==static_cast<int>(length) && EVP_EncryptFinal_ex(c.ctx,tail,&m)==1 && m==0 && EVP_CIPHER_CTX_ctrl(c.ctx,EVP_CTRL_GCM_GET_TAG,16,tag)==1;
	}
	bool open(const std::uint8_t* key,const std::uint8_t* nonce,const std::uint8_t* aad,std::size_t size,const std::uint8_t* in,std::size_t length,const std::uint8_t* tag,std::uint8_t* out){
		Context c; int n=0,m=0; SecretBuffer<16> tail;
		return c.ctx && EVP_DecryptInit_ex(c.ctx,EVP_aes_256_gcm(),nullptr,key,nonce)==1 && EVP_DecryptUpdate(c.ctx,nullptr,&n,aad,static_cast<int>(size))==1 && EVP_DecryptUpdate(c.ctx,out,&n,in,static_cast<int>(length))==1 && n==static_cast<int>(length) && EVP_CIPHER_CTX_ctrl(c.ctx,EVP_CTRL_GCM_SET_TAG,16,const_cast<std::uint8_t*>(tag))==1 && EVP_DecryptFinal_ex(c.ctx,tail.data(),&m)==1 && m==0;
	}
};
#endif
struct Rng { unsigned next=1; bool operator()(std::uint8_t* out,std::size_t n){ for(std::size_t i=0;i<n;++i){ out[i]=static_cast<std::uint8_t>(next++); } return true; } };
template<std::size_t N> void fill(SecretBuffer<N>& b,std::uint8_t v){ std::memset(b.data(),v,N); }
template<std::size_t N> bool zero(const SecretBuffer<N>& b){ return std::all_of(b.data(),b.data()+N,[](std::uint8_t v){ return v==0; }); }
void testRecord(){
	Aead aead; Rng rng; VaultDataBinding binding; binding.vault.fill(7); binding.record=2; binding.generation=3;
	SecretBuffer<32> dek,plain,out,wrong; fill(dek,0x11); fill(plain,0x22); fill(wrong,0x33);
	VaultDataImage<32> image; CHECK(sealVaultData(image,binding,dek,plain,aead,rng));
	const std::uint8_t expected[48]={0xce,0x41,0xac,0xca,0xd9,0xee,0x95,0x4d,0x66,0x67,0xcb,0x02,0x64,0xde,0x74,0x62,0x23,0x36,0x80,0x49,0x2f,0x56,0xb1,0x81,0xe8,0x5a,0x56,0x13,0xed,0x1b,0xad,0x22,0xd7,0x0a,0xf7,0xac,0x9e,0xd6,0xe9,0xab,0x11,0x6e,0x29,0xc1,0x5f,0x41,0x2d,0xcf};
	CHECK(std::memcmp(image.bytes.data()+45,expected,sizeof(expected))==0);
	auto open=[&](const VaultDataImage<32>& value,const VaultDataBinding& b,const SecretBuffer<32>& key){ return openVaultData(out,b,key,value.bytes.data(),value.bytes.size(),aead); };
	CHECK(open(image,binding,dek) && std::memcmp(out.data(),plain.data(),32)==0);
	CHECK(!open(image,binding,wrong) && zero(out));
	for(std::size_t i=0;i<image.bytes.size();++i){ auto bad=image; bad.bytes[i]^=1; fill(out,0xff); CHECK(!open(bad,binding,dek) && zero(out)); }
	for(std::size_t i=0;i<image.bytes.size();++i){ fill(out,0xff); CHECK(!openVaultData(out,binding,dek,image.bytes.data(),i,aead) && zero(out)); }
	CHECK(!openVaultData(out,binding,dek,image.bytes.data(),image.bytes.size()+1,aead));
	auto different=binding; ++different.generation; CHECK(!open(image,different,dek));
	different=binding; ++different.record; CHECK(!open(image,different,dek));
	different=binding; ++different.vault[0]; CHECK(!open(image,different,dek));
	auto old=image; CHECK(!sealVaultData(image,binding,dek,plain,aead,[](std::uint8_t*,std::size_t){ return false; }) && image.bytes==old.bytes);
	CHECK(!sealVaultData(image,binding,dek,plain,aead,[](std::uint8_t* p,std::size_t n){ std::memset(p,0,n); return true; }) && image.bytes==old.bytes);
	CHECK(!sealVaultData(image,binding,dek,dek,aead,rng)); CHECK(!openVaultData(dek,binding,dek,image.bytes.data(),image.bytes.size(),aead));
	CHECK(sealVaultData(image,binding,dek,plain,aead,rng) && image.bytes!=old.bytes); CHECK(open(image,binding,dek));
}
// AEADが認証前の途中平文を出力する場合でも、失敗後の一時領域を消去する。
void testScratch(){
	Aead aead; Rng rng; VaultDataBinding binding; binding.vault.fill(7); binding.record=1; binding.generation=1;
	SecretBuffer<32> dek; SecretBuffer<1536> plain,out; fill(dek,0x11); fill(plain,0x22);
	VaultDataImage<1536> image; CHECK(sealVaultData(image,binding,dek,plain,aead,rng));
	CHECK(vault_data_detail::openScratch(out,binding,dek,image.bytes.data(),image.bytes.size(),aead) && std::memcmp(out.data(),plain.data(),plain.size())==0);
	struct Reject {
		bool open(const std::uint8_t*,const std::uint8_t*,const std::uint8_t*,std::size_t,const std::uint8_t*,std::size_t length,const std::uint8_t*,std::uint8_t* result){ std::fill_n(result,length,0x55); return false; }
	} reject;
	CHECK(!vault_data_detail::openScratch(out,binding,dek,image.bytes.data(),image.bytes.size(),reject) && zero(out));
	CHECK(!openVaultData(out,binding,dek,image.bytes.data(),image.bytes.size(),reject) && zero(out));
	image.bytes.back()^=1; CHECK(!vault_data_detail::openScratch(out,binding,dek,image.bytes.data(),image.bytes.size(),aead) && zero(out));
	// 鍵と出力の同一指定は鍵を破壊せず拒否する。
	CHECK(!vault_data_detail::openScratch(dek,binding,dek,image.bytes.data(),image.bytes.size(),aead) && dek.data()[0]==0x11);
}
template<std::size_t N> void testSize(){
	Aead aead; Rng rng; VaultDataBinding binding; binding.vault.fill(7); binding.record=1; binding.generation=1;
	SecretBuffer<32> dek; SecretBuffer<N> plain,out; fill(dek,0x11); fill(plain,0x22); VaultDataImage<N> image;
	CHECK(sealVaultData(image,binding,dek,plain,aead,rng)); CHECK(openVaultData(out,binding,dek,image.bytes.data(),image.bytes.size(),aead)); CHECK(std::memcmp(out.data(),plain.data(),N)==0);
}
using Journal=StorageJournal<93,16>;
struct Flash {
	std::array<std::array<std::uint8_t,Journal::slotBytes()>,2> slots;
	std::size_t budget=100000;
	bool readable=true;
	Flash(){ for(auto& s:slots){ s.fill(0xff); } }
	bool read(unsigned s,std::size_t off,std::uint8_t* p,std::size_t n){ if(!readable || s>=2 || off>slots[s].size() || n>slots[s].size()-off){ return false; } std::copy_n(slots[s].begin()+off,n,p); return true; }
	bool erase(unsigned s){ for(auto& v:slots[s]){ if(!budget){ return false; } --budget; v=0xff; } return true; }
	bool program(unsigned s,std::size_t off,const std::uint8_t* p,std::size_t n){ CHECK(off%16==0 && n==16); for(std::size_t i=0;i<n;++i){ if(!budget){ return false; } --budget; CHECK((slots[s][off+i]&p[i])==p[i]); slots[s][off+i]&=p[i]; } return true; }
};
void testJournal(){
	using Store=VaultDataJournal<32,16,Flash>; using Step=VaultStoreStep;
	static_assert(Store::slotBytes()==Journal::slotBytes(),"journal size mismatch");
	Aead aead; Rng rng; VaultDataBinding first; first.vault.fill(7); first.record=1; first.generation=1; auto second=first; ++second.generation;
	SecretBuffer<32> dek,plain,next,out,wrong; fill(dek,0x11); fill(plain,0x22); fill(next,0x33); fill(wrong,0x44);
	const auto allowed=[](){ return true; }; const auto denied=[](){ return false; };
	Flash baseline; Store store(baseline); auto before=baseline.slots;
	CHECK(store.beginProvision(first,dek,plain,aead,rng,denied)==Step::Denied && baseline.slots==before);
	CHECK(store.beginProvision(second,dek,plain,aead,rng,allowed)==Step::Invalid);
	CHECK(store.beginProvision(first,dek,plain,aead,rng,allowed)==Step::Pending && baseline.slots==before);
	CHECK(store.beginProvision(first,dek,plain,aead,rng,allowed)==Step::Busy);
	while(store.pending()){ store.advance(allowed); } CHECK(store.state()==Step::Saved);
	CHECK(store.restore(out,first,dek,aead,allowed) && std::memcmp(out.data(),plain.data(),32)==0);
	CHECK(!store.restore(out,first,dek,aead,denied) && zero(out));
	unsigned calls=0; CHECK(!store.restore(out,first,dek,aead,[&](){ return ++calls==1; }) && zero(out));
	CHECK(!store.restore(out,first,wrong,aead,allowed) && zero(out));
	before=baseline.slots;
	CHECK(store.beginProvision(first,dek,plain,aead,rng,allowed)==Step::StorageError && baseline.slots==before);
	CHECK(store.beginUpdate(first,first,dek,next,aead,rng,allowed)==Step::Invalid && baseline.slots==before);
	CHECK(store.beginUpdate(second,first,dek,next,aead,rng,allowed)==Step::Invalid && baseline.slots==before);
	CHECK(store.beginUpdate(first,second,wrong,next,aead,rng,allowed)==Step::StorageError && baseline.slots==before);
	for(const auto& s:baseline.slots){ CHECK(std::search(s.begin(),s.end(),plain.data(),plain.data()+32)==s.end()); }
	// 全書込みバイト境界での電源断を模擬する。復元は外部から指定した期待世代だけを許可する。
	for(std::size_t n=0;n<=2*Store::slotBytes();++n){
		auto flash=baseline; flash.budget=n; Store update(flash);
		CHECK(update.beginUpdate(first,second,dek,next,aead,rng,allowed)==Step::Pending);
		while(update.pending()){ update.advance(allowed); }
		Store reboot(flash);
		const bool old=reboot.restore(out,first,dek,aead,allowed); if(old){ CHECK(std::memcmp(out.data(),plain.data(),32)==0); }
		const bool newer=reboot.restore(out,second,dek,aead,allowed); if(newer){ CHECK(std::memcmp(out.data(),next.data(),32)==0); }
		CHECK(old!=newer); if(update.state()==Step::Saved){ CHECK(newer); }
	}
	// すべての保存ステップとコミット直前の許可失効を検査する。
	for(std::size_t n=0;n<Store::slotBytes()/16;++n){
		auto flash=baseline; Store update(flash); CHECK(update.beginUpdate(first,second,dek,next,aead,rng,allowed)==Step::Pending);
		for(std::size_t i=0;i<n;++i){ CHECK(update.advance(allowed)==Step::Pending); }
		auto snapshot=flash.slots; CHECK(update.advance(denied)==Step::Aborted && flash.slots==snapshot);
		CHECK(update.restore(out,first,dek,aead,allowed)); CHECK(!update.restore(out,second,dek,aead,allowed));
	}
	auto flash=baseline; Store update(flash); CHECK(update.beginUpdate(first,second,dek,next,aead,rng,allowed)==Step::Pending);
	for(std::size_t i=0;i<Store::slotBytes()/16;++i){ CHECK(update.advance(allowed)==Step::Pending); }
	calls=0; CHECK(update.advance([&](){ return ++calls==1; })==Step::Aborted && calls==2); CHECK(update.restore(out,first,dek,aead,allowed));
	CHECK(update.beginUpdate(first,second,dek,next,aead,rng,allowed)==Step::Pending);
	while(update.pending()){ update.advance(allowed); } CHECK(update.state()==Step::Saved);
	CHECK(update.restore(out,second,dek,aead,allowed)); CHECK(!update.restore(out,first,dek,aead,allowed));
	// CRCを再計算できる攻撃者でもタグ改変後に次世代を書き込めない。
	flash.slots[1][8+45]^=1; imageWrite32(flash.slots[1].data()+8+93,keymapCrc(flash.slots[1].data(),8+93));
	CHECK(!update.restore(out,second,dek,aead,allowed) && zero(out));
	auto third=second; ++third.generation; CHECK(update.beginUpdate(second,third,dek,next,aead,rng,allowed)==Step::StorageError);
	Flash invalid; invalid.slots[0][0]=0; Store corrupt(invalid); CHECK(corrupt.beginProvision(first,dek,plain,aead,rng,allowed)==Step::StorageError);
	invalid.readable=false; CHECK(corrupt.beginProvision(first,dek,plain,aead,rng,allowed)==Step::StorageError);
}
void testSnapshot(){
	using Store=VaultSnapshotJournal<32,2,16,Flash>; using Step=VaultStoreStep;
	const std::array<VaultSnapshotSpec,2> specs{{{1,3},{4,4}}};
	VaultSnapshot<32,2> format(specs); CHECK(format.valid());
	const std::uint8_t a[]={1,2,3}, b[]={4,5,6,7}, c[]={8,9}, d[]={10};
	const Store::Records old{{{1,a,sizeof(a)},{4,b,sizeof(b)}}}, next{{{1,c,sizeof(c)},{4,d,sizeof(d)}}};
	SecretBuffer<32> encoded,out,dek; fill(dek,0x11);
	CHECK(format.encode(encoded,old));
	auto invalid=next; invalid[1].id=1;
	CHECK(!format.encode(encoded,invalid));
	Store::Records views{}; CHECK(format.decode(views,encoded) && views[0].size==3 && views[1].size==4);
	invalid=next; invalid[0].size=4; CHECK(!format.encode(encoded,invalid));
	invalid=next; invalid[0].data=nullptr; CHECK(!format.encode(encoded,invalid));
	CHECK(format.encode(encoded,next));
	// ヘッダー・重複ID・長さ・非正規パディングを拒否する。
	for(std::size_t offset: {0u,4u,5u,9u,13u,19u,20u,24u,29u,30u,31u}){
		encoded.data()[offset]^=0x80; CHECK(!format.decode(views,encoded) && !views[0].data && !views[1].data); encoded.data()[offset]^=0x80;
	}
	const std::array<VaultSnapshotSpec,2> duplicate{{{1,3},{1,4}}}, oversized{{{1,3},{4,5}}};
	CHECK((!VaultSnapshot<32,2>(duplicate).valid() && !VaultSnapshot<32,2>(oversized).valid()));
	auto empty=next; empty[0]={1,nullptr,0}; CHECK(format.encode(encoded,empty) && format.decode(views,encoded) && views[0].size==0);
	Aead aead; Rng rng; VaultDataBinding first; first.vault.fill(7); first.record=20; first.generation=1; auto second=first; ++second.generation;
	const auto allowed=[](){ return true; }; const auto denied=[](){ return false; };
	Flash baseline; Store store(baseline,specs);
	CHECK(store.beginProvision(first,dek,old,aead,rng,denied)==Step::Denied);
	CHECK(store.beginProvision(first,dek,old,aead,rng,allowed)==Step::Pending);
	while(store.pending()){ store.advance(allowed); } CHECK(store.state()==Step::Saved);
	auto before=baseline.slots;
	CHECK(store.beginUpdate(first,second,dek,invalid,aead,rng,allowed)==Step::Invalid && baseline.slots==before);
	CHECK(!store.restore(out,first,dek,aead,denied) && zero(out));
	// 電源断の全書込み境界で、2レコードの組合せが旧または新のいずれかになる。
	for(std::size_t n=0;n<=2*Store::slotBytes();++n){
		auto flash=baseline; flash.budget=n; Store update(flash,specs);
		CHECK(update.beginUpdate(first,second,dek,next,aead,rng,allowed)==Step::Pending);
		while(update.pending()){ update.advance(allowed); }
		Store reboot(flash,specs);
		const bool previous=reboot.restore(out,first,dek,aead,allowed);
		if(previous){ CHECK(reboot.decode(views,out) && views[0].size==sizeof(a) && views[1].size==sizeof(b) && !std::memcmp(views[0].data,a,sizeof(a)) && !std::memcmp(views[1].data,b,sizeof(b))); }
		const bool newer=reboot.restore(out,second,dek,aead,allowed);
		if(newer){ CHECK(reboot.decode(views,out) && views[0].size==sizeof(c) && views[1].size==sizeof(d) && !std::memcmp(views[0].data,c,sizeof(c)) && !std::memcmp(views[1].data,d,sizeof(d))); }
		CHECK(previous!=newer); if(update.state()==Step::Saved){ CHECK(newer); }
	}
	// 正しいタグでも別スキーマ・不正な内部形式は読出しと更新を拒否する。
	const std::array<VaultSnapshotSpec,2> other{{{1,3},{5,4}}}; Store mismatched(baseline,other);
	CHECK(!mismatched.restore(out,first,dek,aead,allowed) && zero(out));
	CHECK(mismatched.beginUpdate(first,second,dek,next,aead,rng,allowed)==Step::StorageError && baseline.slots==before);
	Flash malformed; VaultDataJournal<32,16,Flash> raw(malformed); fill(encoded,0xff);
	CHECK(raw.beginProvision(first,dek,encoded,aead,rng,allowed)==Step::Pending);
	while(raw.pending()){ raw.advance(allowed); }
	Store bad(malformed,specs); CHECK(!bad.restore(out,first,dek,aead,allowed) && zero(out));
	CHECK(bad.beginUpdate(first,second,dek,next,aead,rng,allowed)==Step::StorageError);
}
// コミットマーカー書込み中断後は、外部で再照合するまで同じインスタンスから再操作しない。
void testUncertain(){
	using Raw=VaultDataJournal<32,16,Flash>; using Group=VaultSnapshotJournal<32,2,16,Flash>; using Step=VaultStoreStep;
	const std::array<VaultSnapshotSpec,2> specs{{{1,3},{4,4}}};
	const std::uint8_t a[]={1,2,3}, b[]={4,5,6,7}; const Group::Records records{{{1,a,sizeof(a)},{4,b,sizeof(b)}}};
	VaultSnapshot<32,2> format(specs); SecretBuffer<32> plain,out,dek; CHECK(format.encode(plain,records)); fill(dek,0x11);
	Aead aead; Rng rng; VaultDataBinding first; first.vault.fill(7); first.record=20; first.generation=1; auto second=first; ++second.generation;
	const auto allowed=[](){ return true; };
	Flash baseline; Raw initial(baseline); CHECK(initial.beginProvision(first,dek,plain,aead,rng,allowed)==Step::Pending);
	while(initial.pending()){ initial.advance(allowed); } CHECK(initial.state()==Step::Saved);
	for(std::size_t cut=0;cut<16;++cut){
		auto rawFlash=baseline, groupFlash=baseline; rawFlash.budget=groupFlash.budget=2*Raw::slotBytes()-16+cut;
		Raw raw(rawFlash); Group group(groupFlash,specs);
		CHECK(raw.beginUpdate(first,second,dek,plain,aead,rng,allowed)==Step::Pending);
		CHECK(group.beginUpdate(first,second,dek,records,aead,rng,allowed)==Step::Pending);
		while(raw.pending()){ raw.advance(allowed); } while(group.pending()){ group.advance(allowed); }
		CHECK(raw.state()==Step::CommitUncertain && group.state()==Step::CommitUncertain);
		const auto rawBefore=rawFlash.slots, groupBefore=groupFlash.slots; rawFlash.budget=groupFlash.budget=100000;
		unsigned calls=0; const auto guard=[&](){ ++calls; return true; };
		for(const auto& expected:{first,second}){
			fill(out,0xff); CHECK(!raw.restore(out,expected,dek,aead,guard) && zero(out));
			fill(out,0xff); CHECK(!group.restore(out,expected,dek,aead,guard) && zero(out));
		}
		CHECK(raw.beginProvision(first,dek,plain,aead,rng,guard)==Step::CommitUncertain);
		CHECK(group.beginProvision(first,dek,records,aead,rng,guard)==Step::CommitUncertain);
		CHECK(raw.beginUpdate(first,second,dek,plain,aead,rng,guard)==Step::CommitUncertain);
		CHECK(group.beginUpdate(first,second,dek,records,aead,rng,guard)==Step::CommitUncertain);
		raw.abort(); group.abort(); CHECK(raw.advance(guard)==Step::CommitUncertain && group.advance(guard)==Step::CommitUncertain);
		CHECK(!calls && rawFlash.slots==rawBefore && groupFlash.slots==groupBefore);
		Raw restarted(rawFlash); Group restartedGroup(groupFlash,specs);
		CHECK(restarted.restore(out,first,dek,aead,allowed)!=restarted.restore(out,second,dek,aead,allowed));
		CHECK(restartedGroup.restore(out,first,dek,aead,allowed)!=restartedGroup.restore(out,second,dek,aead,allowed));
	}
}
int main(){ testRecord(); testScratch(); testSize<1>(); testSize<4096>(); testJournal(); testSnapshot(); testUncertain(); }

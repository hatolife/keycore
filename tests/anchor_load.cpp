// 0092。回数だけを測る。実チップの電断耐性・保持期間・本人確認を模擬結果で認定しない。
#include <independent_anchor.hpp>
#include <manager_owner_store.hpp>
#include <manager_vault_anchored_snapshot.hpp>
#include <manager_vault_mbedtls.hpp>
#include <bound_registry_records.hpp>
#include <registry_vault.hpp>
#include <vault_key.hpp>
#include <record_output.hpp>
#include <mbedtls/md.h>
#include <cstdlib>
#include <cstring>
#include <iostream>
#define CHECK(x) do { if(!(x)){ std::cerr<<__LINE__<<": "<<#x<<'\n'; std::exit(1); } }while(false)

namespace {
using namespace keycore;
using Byte=std::uint8_t;
using W=OwnerLogWrite;
constexpr unsigned Page=256;
bool allow(){ return true; }
struct Virgin { bool& state; bool operator()() const{ return state; } };
struct Counters {
	unsigned reads=0,commits=0,pages=0;
	std::array<unsigned,8> erase{};
	void print(const char* kind,unsigned slots=2) const{
		std::cout<<kind<<" reads="<<reads<<" commits="<<commits<<" programmed_pages="<<pages
			<<" erases="<<erase[0];
		for(unsigned i=1;i<slots;++i){ std::cout<<","<<erase[i]; }
		std::cout<<'\n';
	}
};
// 同じ装置の別用途・別鍵。確定済み状態だけをRAMに保持する模擬相手。
struct Channel {
	Counters count;
	AnchorScope scope;
	OwnerAnchor head{};
	std::uint32_t remaining=1000000;
	explicit Channel(AnchorPurpose p):scope{{{1}},{{static_cast<Byte>(p)}},1,1,p}{}
	AnchorReceipt reply(const AnchorRequest& r,AnchorStatus status) const{
		return {r,head.revision?AnchorState::Active:AnchorState::Virgin,status,head,remaining};
	}
	bool read(const AnchorRequest& r,AnchorReceipt& out){
		CHECK(r.scope==scope && r.operation==AnchorOperation::Read);
		++count.reads; out=reply(r,AnchorStatus::Read); return true;
	}
	template<class Guard> bool replace(const AnchorRequest& r,Guard guard,AnchorReceipt& out){
		CHECK(r.scope==scope && r.operation==AnchorOperation::Replace && head==r.before && remaining>1 && guard());
		head=r.after; --remaining; ++count.commits; out=reply(r,AnchorStatus::Saved); return true;
	}
};
struct Auth {
	std::array<Byte,32> key{};
	explicit Auth(const Channel& c){ key.fill(static_cast<Byte>(c.scope.purpose)); }
	bool mac(const Byte* data,std::size_t n,Byte* out){
		const auto* md=mbedtls_md_info_from_type(MBEDTLS_MD_SHA256);
		return md && !mbedtls_md_hmac(md,key.data(),key.size(),data,n,out);
	}
};
template<unsigned Slots> struct Flash {
	static_assert(Slots>=2 && Slots<=8,"test geometry");
	Counters& count;
	std::array<std::array<Byte,4096>,Slots> sectors{};
	unsigned cut=UINT32_MAX;
	bool write(Byte* dst,const Byte* src,unsigned n){
		for(unsigned i=0;i<n;++i){
			if(!cut){ return false; }
			if(src){ CHECK(dst[i]==0xff); }
			dst[i]=src?src[i]:0xff;
			if(cut!=UINT32_MAX && !--cut){ return false; }
		}
		return true;
	}
	explicit Flash(Counters& c):count(c){ for(auto& s:sectors){ s.fill(0xff); } }
	bool read(unsigned s,unsigned off,Byte* data,unsigned n){
		CHECK(s<Slots && n==Page && !(off%Page) && off<=4096-Page);
		std::copy_n(sectors[s].data()+off,n,data); return true;
	}
	bool erase(unsigned s){ CHECK(s<Slots); ++count.erase[s]; return write(sectors[s].data(),nullptr,4096); }
	bool program(unsigned s,unsigned off,const Byte* data,unsigned n){
		CHECK(s<Slots && n==Page && !(off%Page) && off<=4096-Page);
		++count.pages; return write(sectors[s].data()+off,data,n);
	}
};
// 試験専用。再起動をまたいでも同一の試験用nonceを繰り返さない。
struct Sequence {
	std::uint64_t next=1;
	bool operator()(Byte* p,std::size_t n){
		CHECK(n==12 || n==16 || n==32);
		std::fill_n(p,n,0);
		for(unsigned i=0;i<8;++i){ p[i]=static_cast<Byte>(next>>(8*i)); }
		++next; return true;
	}
	AnchorId session(){ AnchorId id{}; (*this)(id.data(),id.size()); return id; }
};
using Anchor=IndependentAnchor<Channel>;
template<std::size_t N,unsigned Slots=2> using Log=ManagerOwnerAnchoredLog<N,Page,Flash<Slots>,Auth,Anchor,Slots>;
using Owner=ManagerOwnerStore<Log<252>,decltype(&allow),Virgin>;
InitialOwnerRecord initial(){
	RecoverySnapshot r;
	r.binding.generation=1; r.binding.vault.fill(3);
	auto& c=r.owner.credential;
	c.generation=1; c.version=1; c.iterations=ManagerKdfMin; c.salt.fill(4); c.verifier.fill(5);
	r.owner.attempts={1,1,8}; r.owner.recoveryAttempts={1,1,8};
	VaultKeySlots slots;
	slots.owner.version=slots.recovery.version=1;
	slots.owner.binding=r.binding; slots.recovery.binding=vault_recovery_detail::recoveryBinding(r.binding);
	slots.owner.nonce.fill(6); slots.recovery.nonce.fill(7);
	CHECK(encodeVaultSlots(r.owner.keys,slots,r.binding));
	return r.owner;
}
void cuts(Sequence& seq){
	using Ring=Log<1536+61,8>;
	using Payload=Ring::Payload;
	Channel ch(AnchorPurpose::Oath); Auth auth(ch); Flash<8> flash(ch.count);
	Anchor a(ch,ch.scope,seq.session()); Ring ring(flash,auth,a);
	Payload before{},next{},out{};
	for(unsigned i=1;i<=16;++i){
		next.fill(static_cast<Byte>(i));
		CHECK(ring.append(i==1?nullptr:&before,next,allow)==W::Saved);
		CHECK(flash.sectors[(i-1)%8][3]==7 && ring.load(out)==OwnerLogState::Ready && out==next);
		before=next;
	}
	const auto saved=flash.sectors;
	const auto head=ch.head;
	next.fill(17);
	// 先頭領域に戻る更新の全バイト境界。消去・最終書込みが完了しても未確定なら旧版を選ぶ。
	for(unsigned i=0;i<=4096+Ring::recordBytes();++i){
		flash.cut=i;
		CHECK(ring.append(&before,next,allow)==W::Failed);
		CHECK(!flash.cut && head==ch.head && ch.count.commits==16);
		for(unsigned j=1;j<8;++j){ CHECK(saved[j]==flash.sectors[j]); }
		Anchor b(ch,ch.scope,seq.session()); Ring restart(flash,auth,b);
		CHECK(restart.load(out)==OwnerLogState::Ready && out==before);
		flash.sectors[0]=saved[0];
	}
	flash.cut=UINT32_MAX;
	CHECK(ring.append(&before,next,allow)==W::Saved);
	CHECK(ring.load(out)==OwnerLogState::Ready && out==next);
	// 版17は旧2面配置と同じ領域にある。形式が違えばMACが正しくても拒否する。
	ManagerOwnerAnchoredLog<1536+61,Page,Flash<8>,Auth,Anchor> wrong(flash,auth,a);
	const auto erases=ch.count.erase;
	CHECK(wrong.append(&next,before,allow)==W::Failed && erases==ch.count.erase);
	flash.sectors=saved;
	Anchor b(ch,ch.scope,seq.session()); Ring rollback(flash,auth,b);
	CHECK(rollback.load(out)==OwnerLogState::Fault && ch.count.commits==17);
	// 旧形式も同じ先頭領域に作って読み違いを拒否する。
	Channel old(AnchorPurpose::Oath); Anchor c(old,old.scope,seq.session());
	ManagerOwnerAnchoredLog<1536+61,Page,Flash<8>,Auth,Anchor> legacy(flash,auth,c);
	CHECK(legacy.append(nullptr,before,allow)==W::Saved && flash.sectors[0][3]==1);
	Ring mismatch(flash,auth,c);
	CHECK(mismatch.load(out)==OwnerLogState::Fault);
	std::cout<<"8 slots, "<<4097+Ring::recordBytes()<<" interrupted erases/writes, layout and rollback PASS\n";
}
void attempts(unsigned days,Sequence& seq){
	Channel ch(AnchorPurpose::Owner); Auth auth(ch); Flash<2> flash(ch.count);
	bool virgin=true;
	for(unsigned day=0;day<=days;++day){
		Anchor a(ch,ch.scope,seq.session()); Log<252> log(flash,auth,a); Owner store(log,allow,{virgin},8);
		if(!day){
			CHECK(store.commitInitial(initial(),allow)==EnrollmentCommit::Saved);
			virgin=false; ch.count={}; continue;
		}
		ManagerAttemptBudget<Owner> budget(store,8);
		for(unsigned n=0;n<10;++n){
			CHECK(budget.attempt(allow,[](unsigned){ return ManagerVerifyResult::Mismatch; })==ManagerAttemptResult::Rejected);
			CHECK(budget.attempt(allow,[](unsigned){ return ManagerVerifyResult::Match; })==ManagerAttemptResult::Accepted);
		}
	}
	ch.count.print("attempts");
	CHECK(ch.count.reads==days*80 && ch.count.commits==days*30 && ch.count.pages==days*60);
	CHECK(ch.count.erase[0]==days*15 && ch.count.erase[1]==days*15);
	ch.remaining=1;
	Anchor a(ch,ch.scope,seq.session()); Log<252> log(flash,auth,a);
	Log<252>::Payload payload;
	CHECK(log.load(payload)==OwnerLogState::Ready);
	const auto erases=ch.count.erase;
	CHECK(log.append(&payload,payload,allow)==W::Full && erases==ch.count.erase);
	Owner store(log,allow,{virgin},8);
	ManagerAttemptRecord r;
	CHECK(store.load(r) && r.revision==1+days*30 && r.remaining==8);
	ManagerAttemptBudget<Owner> budget(store,8);
	CHECK(budget.attempt(allow,[](unsigned){ CHECK(false); return ManagerVerifyResult::Match; })==ManagerAttemptResult::StorageError);
	CHECK(ch.count.erase==erases && ch.count.commits==days*30);
}
template<unsigned Slots> void hotp(unsigned days,Sequence& seq){
	constexpr unsigned N=1536;
	using Store=VaultAnchoredSnapshotStore<N,4,Page,Flash<Slots>,Auth,Anchor,Virgin,Slots>;
	using Registry=OathBoundRegistryRecords<2,4>;
	using Vault=OathRegistryVault<N,2,Store,VaultMbedTlsAead,Sequence,decltype(&allow),Registry>;
	Channel ch(AnchorPurpose::Oath); Auth auth(ch); Flash<Slots> flash(ch.count);
	SecretBuffer<32> root,dek; std::memset(root.data(),0x11,32);
	AnchorId vaultId{}; vaultId.fill(7);
	const OathVaultKey key(vaultId,20); CHECK(key.derive(dek,root));
	const std::array<VaultSnapshotSpec,4> specs{{{1,32},{2,OathRecordBytes},{3,OathRecordBytes},{4,OathBindingImage<4>::Bytes}}};
	const Registry registry({0x53533434u,5,44,0x3fffffu&~((1u<<18)|(1u<<20)|(1u<<21))});
	VaultMbedTlsAead aead; bool virgin=true;
	std::uint64_t id=0,expected=0;
	OathRecordOutput output; OathClock clock;
	for(unsigned day=0;day<=days+1;++day){
		Anchor a(ch,ch.scope,seq.session()); Log<N+61,Slots> log(flash,auth,a); Store store(log,{virgin},specs,vaultId,20);
		Vault vault(store,dek,aead,seq,allow,registry);
		if(!day){
			CHECK(vault.provisionEmpty({{1,2,3,4}})==W::Saved); virgin=false;
			SecretBuffer<OathRecordBytes> record; auto* p=record.data();
			p[0]='K'; p[1]='C'; p[2]='O'; p[3]='A'; p[4]=1; p[5]=static_cast<Byte>(OathKind::Hotp);
			p[7]=6; p[10]=20; p[14]=1; p[288]='a'; std::memset(p+544,0x33,20);
			CHECK(vault.insert(1,record,id)==W::Saved && id==1);
			ch.count={}; continue;
		}
		if(day>days){
			ch.count.print("hotp",Slots);
			CHECK(ch.count.reads==days*300 && ch.count.commits==days*100 && ch.count.pages==days*700);
			for(unsigned s=0;s<Slots;++s){
				// 初期投入2回の直後から計数する。
				CHECK(ch.count.erase[s]==days*100/Slots+((s+Slots-2)%Slots<days*100%Slots));
			}
			CHECK(vault.withRecord(id,[&](const Byte* data,std::size_t size,std::uint64_t generation){
				OathRecordView r;
				return generation==expected+2 && viewOathRecord(data,size,r,true) && r.counter==expected;
			}));
			break;
		}
		for(unsigned i=0;i<100;++i){
			// 計算・本人確認は試験用の代替。実コードや認証情報を出力しない。
			std::uint32_t code=0; unsigned digits=0;
			CHECK(output.get(vault,clock,id,OathOutput::Display,{true,true},day*86400000ULL+i*60000ULL,
				[](std::uint64_t,OathOutput,OathEvidence& e){ e={true,true,true,true,false}; return true; },
				[](std::uint64_t,OathOutput){ return true; },
				[&](Byte,const Byte*,std::size_t,std::uint64_t n,unsigned,std::uint32_t& out){
					CHECK(n==expected); out=1; return true;
				},code,digits));
			CHECK(code==1 && digits==6); ++expected;
		}
	}
}
}
int main(int argc,char** argv){
	CHECK(argc==1 || (argc==2 && !std::strcmp(argv[1],"--load")));
	const unsigned days=argc==2?3653:2;
	Sequence seq;
	cuts(seq); attempts(days,seq); hotp<2>(days,seq); hotp<8>(days,seq);
	std::cout<<days<<" synthetic days: owner budget and HOTP persistence PASS\n";
}

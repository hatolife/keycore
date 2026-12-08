#include "manager_paired_log.hpp"
#include <mbedtls/md.h>
#include <cstdlib>
#include <iostream>
using namespace keycore;
#define CHECK(x) do { if(!(x)){ std::cerr<<__LINE__<<": "<<#x<<'\n'; std::exit(1); } }while(false)
struct Auth {
	std::array<std::uint8_t,32> key{};
	bool mac(const std::uint8_t* p,std::size_t n,std::uint8_t* out){ const auto* md=mbedtls_md_info_from_type(MBEDTLS_MD_SHA256); return md && mbedtls_md_hmac(md,key.data(),key.size(),p,n,out)==0; }
};
template<std::size_t N> struct Flash {
	std::array<std::array<std::uint8_t,N>,2> bytes;
	std::size_t& budget;
	Flash(std::size_t& b):budget(b){ for(auto& x:bytes){ x.fill(0xff); } }
	bool read(unsigned s,std::size_t p,std::uint8_t* out,std::size_t n){ if(s>=2 || p>=N || n!=256 || p%256 || n>N-p){ return false; } std::copy_n(bytes[s].data()+p,n,out); return true; }
	bool erase(unsigned s){ if(s>=2){ return false; } bytes[s].fill(0xff); return true; }
	bool program(unsigned s,std::size_t p,const std::uint8_t* in,std::size_t n){
		if(s>=2 || p>=N || n!=256 || p%256 || n>N-p){ return false; }
		for(std::size_t i=0;i<n;++i){ if(!budget || (bytes[s][p+i]&in[i])!=in[i]){ return false; } --budget; bytes[s][p+i]&=in[i]; } return true;
	}
};
struct Anchor {
	ManagerPairAnchor current{}; OwnerAnchorWrite result=OwnerAnchorWrite::Saved; bool uncertainSaved=false; unsigned writes=0;
	bool load(ManagerPairAnchor& out){ out=current; return true; }
	template<class Guard> OwnerAnchorWrite replace(const ManagerPairAnchor& before,const ManagerPairAnchor& after,Guard guard){
		++writes;
		if(!(before==current)){ return OwnerAnchorWrite::Conflict; }
		if(!guard()){ return OwnerAnchorWrite::Denied; }
		if(result==OwnerAnchorWrite::Saved || (result==OwnerAnchorWrite::Uncertain && uncertainSaved)){ current=after; }
		return result;
	}
};
using Log=ManagerPairedLog<252,93,256,Flash<512>,Auth,Flash<256>,Auth,Anchor>;
using S=OwnerLogState; using W=OwnerLogWrite;
bool same(const Log::Payload& a,const Log::Payload& b){ return a.owner==b.owner && a.data==b.data; }
void testPair(){
	Auth oa,da; oa.key.fill(0x12); da.key.fill(0x34); auto yes=[](){ return true; };
	Log::Payload a,b,out; a.owner.fill(1); a.data.fill(2); b.owner.fill(3); b.data.fill(4);
	std::size_t budget=768; Flash<512> owner(budget); Flash<256> data(budget); Anchor anchor;
	// 初回の全書込みバイト境界を検証する。両領域の準備完了まで未登録アンカーを維持する。
	for(std::size_t cut=0;cut<=768;++cut){
		std::size_t left=cut; Flash<512> o(left); Flash<256> d(left); Anchor h; Log log(o,oa,d,da,h);
		const auto r=log.append(nullptr,a,yes); Log reboot(o,oa,d,da,h); out=b;
		if(cut==768){ CHECK(r==W::Saved && h.writes==1 && reboot.load(out)==S::Ready && same(out,a)); }
		else{ CHECK(r==W::Failed && h.writes==0 && reboot.load(out)==S::Empty && same(out,b)); }
	}
	Log first(owner,oa,data,da,anchor);
	Log::Payload emptyCheck=b; CHECK(first.loadOwner(emptyCheck.owner)==S::Empty && same(emptyCheck,b));
	CHECK(first.appendParts(nullptr,&a.data,a.owner,a.data,yes)==W::Denied && first.appendParts(&a.owner,nullptr,a.owner,a.data,yes)==W::Denied && anchor.writes==0);
	CHECK(first.appendParts(nullptr,nullptr,a.owner,a.data,yes)==W::Saved);
	CHECK(first.loadOwner(emptyCheck.owner)==S::Ready && emptyCheck.owner==a.owner && emptyCheck.data==b.data);
	for(std::size_t cut=0;cut<=768;++cut){
		std::size_t left=cut; Flash<512> o(left); Flash<256> d(left); o.bytes=owner.bytes; d.bytes=data.bytes; Anchor h=anchor; Log log(o,oa,d,da,h);
		const auto r=log.appendParts(&a.owner,&a.data,b.owner,b.data,yes); Log reboot(o,oa,d,da,h);
		if(cut==768){ CHECK(r==W::Saved && h.writes==2 && reboot.load(out)==S::Ready && same(out,b)); }
		else{ CHECK(r==W::Failed && h.writes==1 && h.current==anchor.current && reboot.load(out)==S::Ready && same(out,a)); }
	}
	// 各許可検査位置で失効させ、確定前のデータを公開しない。
	for(unsigned stop=1;stop<=13;++stop){
		std::size_t left=768; Flash<512> o(left); Flash<256> d(left); o.bytes=owner.bytes; d.bytes=data.bytes; Anchor h=anchor; Log log(o,oa,d,da,h); unsigned calls=0;
		const auto r=log.append(&a,b,[&](){ return ++calls<stop; }); Log reboot(o,oa,d,da,h);
		if(r==W::Saved){ CHECK(calls<stop && reboot.load(out)==S::Ready && same(out,b)); }
		else{ CHECK(r==W::Denied && h.current==anchor.current && reboot.load(out)==S::Ready && same(out,a)); }
	}
	for(bool saved:{false,true}){
		std::size_t left=768; Flash<512> o(left); Flash<256> d(left); o.bytes=owner.bytes; d.bytes=data.bytes; Anchor h=anchor; h.result=OwnerAnchorWrite::Uncertain; h.uncertainSaved=saved; Log log(o,oa,d,da,h);
		CHECK(log.appendParts(&a.owner,&a.data,b.owner,b.data,yes)==W::Uncertain && log.load(out)==S::Fault && log.append(&a,b,yes)==W::Uncertain);
		Log reboot(o,oa,d,da,h); CHECK(reboot.load(out)==S::Ready && same(out,saved?b:a));
	}
	// 一方だけ期待値が異なる場合も拒否し、同一画像は書込みを行わない。
	{ const auto writes=anchor.writes; const auto left=budget; auto wrong=a; wrong.data[0]^=1;
		CHECK(first.append(&wrong,b,yes)==W::Conflict); wrong=a; wrong.owner[0]^=1;
		CHECK(first.append(&wrong,b,yes)==W::Conflict && first.append(&a,a,yes)==W::Saved && anchor.writes==writes && budget==left);
	}
	// 片方だけの更新は他方の画像・世代を保持する。
	budget=768; const auto previousData=data.bytes; auto only=a; only.owner=b.owner;
	CHECK(first.append(&a,only,yes)==W::Saved && data.bytes==previousData && anchor.current.owner.revision==2 && anchor.current.data.revision==1);
	CHECK(first.append(&a,b,yes)==W::Conflict && first.load(out)==S::Ready && same(out,only));
	budget=768; const auto previousOwner=owner.bytes; CHECK(first.append(&only,b,yes)==W::Saved && owner.bytes==previousOwner && anchor.current.owner.revision==2 && anchor.current.data.revision==2);
	// 半登録・片方だけの破損・古い画像を拒否し、正常な側の画像も出力しない。
	{ Anchor h=anchor; h.current.data={}; Log broken(owner,oa,data,da,h); out=a; CHECK(broken.load(out)==S::Fault && same(out,a)); }
	{ const auto previous=data.bytes; data.bytes[1][10]^=1; Log broken(owner,oa,data,da,anchor); out=a; CHECK(broken.loadOwner(out.owner)==S::Fault && same(out,a) && broken.load(out)==S::Fault); data.bytes=previous; }
	{ const auto previous=data.bytes; data.bytes[1][10]^=1; Log broken(owner,oa,data,da,anchor); auto wrong=b; wrong.owner[0]^=1; const auto writes=anchor.writes;
		CHECK(broken.append(&wrong,b,yes)==W::Failed && anchor.writes==writes && broken.load(out)==S::Fault); data.bytes=previous;
	}
	{ data.bytes=previousData; Log broken(owner,oa,data,da,anchor); CHECK(broken.load(out)==S::Fault && same(out,a)); }
}
int main(){ testPair(); std::cout<<"manager paired log PASS\n"; }

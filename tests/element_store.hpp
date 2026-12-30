#pragma once
#include "../keycore/auth/element/registered_element.hpp"
#include "se050_device_fixture.hpp"

namespace {
// 独立した認証済み記録と、途中で書込みが止まるローカルFlashを別々に模擬する。
struct ElementFlash {
	using Sector=std::array<Byte,4096>;
	std::array<Sector,2> sectors{};
	unsigned operations=0,cut=0;
	bool unreadable=false;
	bool read(unsigned s,std::size_t p,Byte* out,std::size_t n){
		CHECK(s<2 && n==256 && p%256==0 && p<=4096-n);
		if(unreadable){ return false; }
		std::copy_n(sectors[s].data()+p,n,out);
		return true;
	}
	bool erase(unsigned s){
		CHECK(s<2);
		const bool partial=++operations==cut;
		std::fill_n(sectors[s].data(),partial?201:4096,0xff);
		return !partial;
	}
	bool program(unsigned s,std::size_t p,const Byte* data,std::size_t n){
		CHECK(s<2 && n==256 && p%256==0 && p<=4096-n);
		const bool partial=++operations==cut;
		for(std::size_t i=0;i<(partial?119:n);++i){
			CHECK(sectors[s][p+i]==255);
			sectors[s][p+i]=data[i];
		}
		return !partial;
	}
};
struct ElementChannel {
	OwnerAnchor head{};
	std::uint32_t remaining=1000;
	unsigned reads=0,before=0,after=0;
	bool current=true;
	bool* revoke=nullptr;
	unsigned revokeAt=0;
	bool read(const AnchorRequest& r,AnchorReceipt& out){
		++reads;
		if(!current){ return false; }
		out={r,head.revision?AnchorState::Active:AnchorState::Virgin,AnchorStatus::Read,head,remaining};
		return true;
	}
	template<class Guard> bool replace(const AnchorRequest& r,Guard guard,AnchorReceipt& out){
		CHECK(r.scope.purpose==AnchorPurpose::Element && r.scope.object==0x4b43454c);
		if(revoke && r.after.revision==revokeAt){ *revoke=false; }
		if(!current || !remaining || !(r.before==head) || r.after.revision==before || !guard()){ return false; }
		head=r.after; --remaining;
		out={r,AnchorState::Active,AnchorStatus::Saved,head,remaining};
		return head.revision!=after;
	}
};
// 合成データの再現専用。実機は再起動・中断後も新しい暗号乱数を使う。
struct Nonces {
	std::uint32_t calls=0,deny=0;
	bool operator()(Byte* data,std::size_t n){
		CHECK(n==12);
		static std::uint32_t sequence=0;
		CHECK(sequence<UINT32_MAX);
		vault_data_detail::put32(data,++sequence);
		return ++calls!=deny;
	}
};
using Protection=DeviceKeys::ElementLog<Nonces>;
using Registry=ElementRegistry<ElementFlash,Protection,ElementChannel>;
using Mode=ElementState;
using Resolve=ElementRecovery;
AnchorScope elementScope(const Byte* fixture){
	AnchorScope s{profile().identity.board,{},13,Registry::Object,AnchorPurpose::Element};
	std::copy_n(fixture+32,16,s.key.begin());
	return s;
}
}

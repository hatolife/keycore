#pragma once
#include "../keycore/auth/element/se050.hpp"

namespace {
using namespace keycore;
using Byte=std::uint8_t;
using R=ElementResult;
Se050Profile profile(){
	Se050Profile p;
	p.identity.chip[0]=1; p.identity.board[0]=2;
	p.identity.principal=0x4b410001; p.identity.epoch=5;
	p.session[0]=3;
	// 実機の版を仮定せず、応答照合用の合成値を使用する。
	p.version={{3,7,9,0,2,1,4}};
	return p;
}
ElementKey credential(){
	ElementKey key{profile().identity,ElementPurpose::FidoEs256,0x4b430001,8};
	key.rp.fill(0x12); key.credential.fill(0x34);
	return key;
}
using AuthData=std::array<Byte,37>;
inline AuthData data(Byte flags=1){
	AuthData bytes{}; const auto rp=credential().rp;
	std::copy(rp.begin(),rp.end(),bytes.begin()); bytes[32]=flags; bytes[36]=7; return bytes;
}
inline ElementHash client(){ ElementHash hash{}; hash.fill(0x56); return hash; }
ElementHash digest(Byte flags=1);
bool clear(const ElementOutput& out){
	return out.signature.size==0 && out.signature.der==decltype(out.signature.der){} && out.created==ElementHandle{};
}

struct Authority {
	// 固定の試験要求のみ。独立カウンターは0129の結合試験で扱う。
	template<class Check,class Sign> bool assertion(const ElementRequest&,Check,Sign sign){ return sign(); }
	ElementInput sample{0,9,0,true,false};
	bool valid=true, uv=false;
	ElementOperation expected=ElementOperation::Generate;
	ElementHandle registered{};
	ElementKey target=credential();
	ElementInput input() const{ return sample; }
	bool allows(const ElementRequest& r) const{
		if(!valid || r.operation!=expected || !(r.handle.key==target) || r.usbGeneration!=9){ return false; }
		if(r.operation==ElementOperation::Generate){ return registered==ElementHandle{} && r.handle.point==ElementPoint{}; }
		if(!(registered==r.handle)){ return false; }
		if(r.operation==ElementOperation::Delete){ return true; }
		return r.userVerified==uv && r.digest==digest(uv?5:1);
	}
};
}

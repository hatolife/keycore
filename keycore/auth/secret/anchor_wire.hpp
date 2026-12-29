#pragma once
#include "independent_anchor.hpp"

namespace keycore {
// 0092。相互認証済みの1接続専用。生の構造体、可変長、任意の版や予約値を受け付けない。
enum class AnchorStep:std::uint8_t { Request=1, Challenge, Permit, Abort, Receipt };
struct AnchorMessage {
	AnchorStep step{};
	AnchorReceipt body{};
	AnchorId challenge{};
};
using AnchorFrame=std::array<std::uint8_t,200>;

class AnchorWire {
	using Byte=std::uint8_t;
	using Step=AnchorStep;
	using Status=AnchorStatus;
	static void put(Byte* p,std::uint32_t v){
		for(unsigned i=0;i<4;++i){ p[i]=static_cast<Byte>(v>>(i*8)); }
	}
	static std::uint32_t get(const Byte* p){
		std::uint32_t value=0;
		for(unsigned i=0;i<4;++i){ value|=std::uint32_t(p[i])<<(i*8); }
		return value;
	}
	static void put(Byte* p,const OwnerAnchor& value){
		put(p,value.revision);
		std::copy_n(value.tag.data(),32,p+4);
	}
	static OwnerAnchor head(const Byte* p){
		OwnerAnchor result{get(p),{}};
		std::copy_n(p+4,32,result.tag.begin());
		return result;
	}
	static bool version(const OwnerAnchor& a){ return (a.revision==0)==(a.tag==OwnerAnchor{}.tag); }
	static bool valid(const AnchorMessage& m){
		const auto& b=m.body;
		const auto& r=b.request;
		const bool replace=r.operation==AnchorOperation::Replace;
		const bool challenge=m.challenge!=AnchorId{};
		if(!r.scope.valid() || r.session==AnchorId{} || !r.sequence){ return false; }
		if(replace){
			if(!version(r.before) || !version(r.after) || r.before.revision==UINT32_MAX ||
				r.after.revision!=r.before.revision+1 || r.after.tag==r.before.tag){ return false; }
		}else if(r.operation!=AnchorOperation::Read || !(r.before==OwnerAnchor{}) ||
			!(r.after==OwnerAnchor{}) || challenge){ return false; }
		if(m.step!=Step::Receipt){
			if(b.status!=Status::Unknown || b.state!=AnchorState::Unknown || b.remaining ||
				!(b.current==OwnerAnchor{})){ return false; }
			if(m.step==Step::Request){ return !challenge; }
			return challenge && (m.step==Step::Challenge || m.step==Step::Permit || m.step==Step::Abort);
		}
		if(!b.remaining || !version(b.current) ||
			b.state!=(b.current.revision?AnchorState::Active:AnchorState::Virgin)){ return false; }
		if(!replace){ return b.status==Status::Read; }
		switch(b.status){
		case Status::Saved:return challenge && b.current==r.after;
		case Status::Conflict:return !challenge && !(b.current==r.before);
		case Status::Failed:return b.current==r.before;
		case Status::Denied:return challenge && b.current==r.before;
		default:return false;
		}
	}
public:
	static bool encode(const AnchorMessage& m,AnchorFrame& frame){
		frame={};
		if(!valid(m)){ return false; }
		const auto& b=m.body;
		const auto& r=b.request;
		auto* p=frame.data();
		p[0]='K'; p[1]='C'; p[2]='A'; p[3]='R'; p[4]=1;
		p[5]=static_cast<Byte>(m.step); p[6]=static_cast<Byte>(r.operation); p[7]=static_cast<Byte>(r.scope.purpose);
		std::copy_n(r.scope.device.data(),16,p+8); std::copy_n(r.scope.key.data(),16,p+24);
		put(p+40,r.scope.generation); put(p+44,r.scope.object);
		std::copy_n(r.session.data(),16,p+48); put(p+64,r.sequence);
		put(p+68,r.before); put(p+104,r.after);
		std::copy_n(m.challenge.data(),16,p+140);
		p[156]=static_cast<Byte>(b.state); p[157]=static_cast<Byte>(b.status);
		put(p+160,b.current); put(p+196,b.remaining);
		return true;
	}
	static bool decode(const Byte* p,std::size_t size,AnchorMessage& out){
		out={};
		if(!p || size!=AnchorFrame{}.size() || p[0]!='K' || p[1]!='C' || p[2]!='A' || p[3]!='R' ||
			p[4]!=1 || p[158] || p[159]){ return false; }
		AnchorMessage m;
		auto& b=m.body;
		auto& r=b.request;
		m.step=static_cast<Step>(p[5]); r.operation=static_cast<AnchorOperation>(p[6]);
		r.scope.purpose=static_cast<AnchorPurpose>(p[7]);
		std::copy_n(p+8,16,r.scope.device.begin()); std::copy_n(p+24,16,r.scope.key.begin());
		r.scope.generation=get(p+40); r.scope.object=get(p+44);
		std::copy_n(p+48,16,r.session.begin()); r.sequence=get(p+64);
		r.before=head(p+68); r.after=head(p+104);
		std::copy_n(p+140,16,m.challenge.begin());
		b.state=static_cast<AnchorState>(p[156]); b.status=static_cast<Status>(p[157]);
		b.current=head(p+160); b.remaining=get(p+196);
		if(!valid(m)){ return false; }
		out=m;
		return true;
	}
};
}

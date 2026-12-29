// 実ドライバを使わずにCortex-M33で境界処理と既存のLogを実体化する。製品にはリンクしない。
#include "../keycore/auth/secret/independent_anchor.hpp"

namespace {
using namespace keycore;
using Guard=bool(*)(void*);
struct Channel {
	bool (*query)(const AnchorRequest&,AnchorReceipt&);
	bool (*replaceIf)(const AnchorRequest&,Guard,void*,AnchorReceipt&);
	bool read(const AnchorRequest& request,AnchorReceipt& result){ return query(request,result); }
	template<class Check> bool replace(const AnchorRequest& request,Check& guard,AnchorReceipt& result){
		return replaceIf(request,[](void* p){ return (*static_cast<Check*>(p))(); },&guard,result);
	}
};
struct Flash {
	bool (*read)(unsigned,std::size_t,std::uint8_t*,std::size_t);
	bool (*erase)(unsigned);
	bool (*program)(unsigned,std::size_t,const std::uint8_t*,std::size_t);
};
struct Auth { bool (*mac)(const std::uint8_t*,std::size_t,std::uint8_t*); };
using Anchor=IndependentAnchor<Channel>;
using Log=ManagerOwnerAnchoredLog<256,256,Flash,Auth,Anchor>;
static_assert(sizeof(Anchor)<=192,"review RP2350 anchor allocation");
}
extern "C" keycore::OwnerLogWrite keycore_test_anchor_append(Log& log,const Log::Payload* previous,
		const Log::Payload& next,bool(*guard)()){
	return log.append(previous,next,guard);
}
extern "C" keycore::AnchorResolution keycore_test_anchor_recover(Anchor& anchor){ return anchor.reconcile(); }
extern "C" keycore::OwnerLogState keycore_test_anchor_load(Log& log,Log::Payload& out){ return log.load(out); }

#include "fido_presence_settings.hpp"
#ifdef NDEBUG
#undef NDEBUG
#endif
#include <cassert>
using namespace ss44;
using keycore::PresenceMode;
void testRoundTrip(){
	const FidoPresenceConfig policies[]={
		{},
		{{PresenceMode::Any,0,0},FidoInputPolicy::Forward,FidoNoticeStyle::None},
		{{PresenceMode::Key,1,0},FidoInputPolicy::Suppress,FidoNoticeStyle::Mono},
		{{PresenceMode::Hold,2,10000},FidoInputPolicy::SuppressOnSuccess,FidoNoticeStyle::Rgb},
		{{PresenceMode::Chord,3,0},FidoInputPolicy::SuppressOnSuccess,FidoNoticeStyle::None},
		{{PresenceMode::Chord,7,0},FidoInputPolicy::Forward,FidoNoticeStyle::Rgb}
	};
	for(const auto& p:policies){
		FidoPresenceRecord image{},again{};
		FidoPresenceConfig decoded{};
		assert(encodeFidoPresence(image,p,ConfigApprovalKeys));
		assert(decodeFidoPresence(decoded,image.data(),image.size(),ConfigApprovalKeys));
		assert(encodeFidoPresence(again,decoded,ConfigApprovalKeys) && image==again);
		assert(decoded.presence.mode==p.presence.mode && decoded.presence.keys==p.presence.keys && decoded.presence.holdMs==p.presence.holdMs && decoded.input==p.input && decoded.notice==p.notice);
	}
	FidoPresenceRecord image{};
	assert(encodeFidoPresence(image,{},ConfigApprovalKeys));
	assert((image==FidoPresenceRecord{{'K','C','F','P',1,2,1,1,0,0,16,0,232,3,0,0}}));
}
void testInvalid(){
	const FidoPresenceConfig invalid[]={
		{{PresenceMode::Bootsel,0,0}},{{PresenceMode::Dedicated,0,0}},{{static_cast<PresenceMode>(255),0,0}},
		{{PresenceMode::Key,1ull<<32,0}},{{PresenceMode::Key,ConfigEntryKeys&-ConfigEntryKeys,0}},
		{{PresenceMode::Hold,1,19}},{{PresenceMode::Hold,1,10001}},{{PresenceMode::Chord,1,0}},
		{{PresenceMode::Key,1,0},FidoInputPolicy::SuppressOnSuccess},
		{{PresenceMode::Chord,7,0},FidoInputPolicy::SuppressOnSuccess},
		{{PresenceMode::Key,1,0},static_cast<FidoInputPolicy>(3)},
		{{PresenceMode::Key,1,0},FidoInputPolicy::Forward,static_cast<FidoNoticeStyle>(3)}
	};
	FidoPresenceRecord image{},original{};
	assert(encodeFidoPresence(original,{},ConfigApprovalKeys)); image=original;
	for(const auto& p:invalid){ assert(!encodeFidoPresence(image,p,ConfigApprovalKeys) && image==original); }
	FidoPresenceConfig out{{PresenceMode::Key,1,0},FidoInputPolicy::Forward,FidoNoticeStyle::None};
	auto reject=[&](const std::uint8_t* data,std::size_t size,std::uint32_t settings=ConfigApprovalKeys){
		assert(!decodeFidoPresence(out,data,size,settings));
		assert(out.presence.mode==PresenceMode::Key && out.presence.keys==1 && !out.presence.holdMs && out.input==FidoInputPolicy::Forward && out.notice==FidoNoticeStyle::None);
	};
	for(std::size_t n=0;n<image.size();++n){ reject(image.data(),n); }
	reject(image.data(),image.size()+1); reject(nullptr,image.size());
	for(unsigned i=0;i<8;++i){ image=original; image[i]=255; reject(image.data(),image.size()); }
	image=original; image[11]=128; reject(image.data(),image.size());
	image=original; image[15]=1; reject(image.data(),image.size());
	reject(original.data(),original.size(),1u<<20);
	assert(!encodeFidoPresence(image,{},1u<<20));
}
void testSettingsValidation(){
	keycore::ManagerAccess access({true,true,false});
	auto apply=[](const FidoPresenceConfig&){ return true; };
	auto permissive=[](const FidoPresenceConfig&){ return true; };
	auto strict=[](const FidoPresenceConfig& p){ return p.valid(1u<<20); };
	FidoPresenceSettings settings(access,apply,permissive),board(access,apply,strict),unavailable(access,nullptr,permissive),unvalidated(access,apply,nullptr);
	assert(settings.accepts({}));
	assert(!settings.accepts({{PresenceMode::Bootsel,0,0}}));
	assert(!settings.accepts({{PresenceMode::Key,1ull<<32,0}}));
	assert(!settings.accepts({{PresenceMode::Key,ConfigEntryKeys&-ConfigEntryKeys,0}}));
	assert(!board.accepts({}) && board.accepts({{PresenceMode::Key,1,0}}));
	assert(!unavailable.accepts({}) && !unvalidated.accepts({}));
}
void testReservedKeys(){
	const FidoPresenceConfig initial{};
	assert(initial.withinReservedKeys(FidoCaptureMask));
	assert(!initial.withinReservedKeys(0));
	const FidoPresenceConfig key{{PresenceMode::Key,1,0}};
	const FidoPresenceConfig chord{{PresenceMode::Chord,3,0}};
	const FidoPresenceConfig any{{PresenceMode::Any,0,0}};
	assert(key.valid(ConfigApprovalKeys) && !key.withinReservedKeys(FidoCaptureMask));
	assert(key.withinReservedKeys(3) && chord.withinReservedKeys(3) && !chord.withinReservedKeys(1));
	assert(any.valid(ConfigApprovalKeys) && !any.withinReservedKeys(FidoCaptureMask) && any.withinReservedKeys(ConfigAllowedKeys));
}
int main(){ testRoundTrip(); testInvalid(); testSettingsValidation(); testReservedKeys(); }

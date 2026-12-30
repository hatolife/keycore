#pragma once
#include <history_manager.hpp>

namespace keycore {
// 48 KiBの履歴用HID。確定済みのメタデータだけを保持する。生の設定画像は返さない。
class HistoryHidCache {
	using Packet=std::array<std::uint8_t,16>;
	using Word=std::uint32_t;
	std::uint8_t history_=0,profiles_=0;
	std::array<HistoryManagerEntry,10> entries_{};
	std::size_t count_=0;
public:
	// 起動時の復元または保存成功後、検査済みの状態から更新する。
	template<class Snapshot> void remember(const Snapshot& snapshot){
		static_assert(std::tuple_size<decltype(Snapshot::entries)>::value==10,"history HID capacity");
		history_=profiles_=0; count_=snapshot.count;
		for(std::size_t i=0;i<count_;++i){
			const auto& e=snapshot.entries[i];
			entries_[i]={e.info,e.nameLength,e.name};
			if(e.info.kind==HistoryEntryKind::History){ ++history_; }else{ ++profiles_; }
		}
	}
	void diagnostic(Packet& response,HistoryBootSource source,HistoryLimits limits,bool ready,Word revision) const{
		response[4]=static_cast<std::uint8_t>(source);
		response[5]=static_cast<std::uint8_t>(limits.history);
		response[6]=static_cast<std::uint8_t>(limits.profiles);
		response[7]=history_; response[8]=profiles_; response[9]=ready; response[10]=10; response[11]=48;
		imageWrite32(response.data()+12,revision);
	}
	std::uint8_t entry(const Packet& request,Packet& response,bool ready,Word revision,bool name) const{
		if(!ready){ return 4; }
		if(imageRead32(request.data()+4)!=revision){ return 7; }
		const auto index=request[8],part=request[9];
		for(std::size_t i=10;i<request.size();++i){ if(request[i]){ return 2; } }
		if(index>=count_ || part>=(name?4:1)){ return 2; }
		const auto& e=entries_[index];
		imageWrite32(response.data()+4,revision);
		if(name){ std::copy_n(e.name.data()+part*8,8,response.data()+8); return 0; }
		response[8]=index; response[9]=part;
		imageWrite32(response.data()+10,e.info.id);
		response[14]=(e.info.kind==HistoryEntryKind::Profile?1u:0u)|(e.info.active?2u:0u)|
			(e.info.protectedEntry?4u:0u)|(e.info.recoveryRequired?8u:0u);
		response[15]=e.nameLength;
		return 0;
	}
};

// op27と6回のop28で受けるKCHI v1の編集要求。受付時に構文・対象版・余白を検査する。
// 容量、保護、現用、画像と削除対象の照合は保存サービスで改めて行う。
struct HistoryHidCommand {
	HistoryEditRequest edit{};
	HistoryLimits limits{};
	std::array<std::uint32_t,10> selected{};
	std::size_t count=0;
	bool resize=false;
	static bool decode(const std::uint8_t* data,std::size_t size,std::uint32_t revision,HistoryHidCommand& out){
		out={};
		if(!data || size!=48 || !revision || imageRead32(data)!=revision){ return false; }
		HistoryHidCommand c;
		const auto kind=data[4];
		if(kind==6){
			if(data[5]>10 || !data[6] || data[6]>10 || data[5]+data[6]>10 || data[7]>10){ return false; }
			c.limits={data[5],data[6]}; c.count=data[7]; c.resize=true;
			for(std::size_t i=0;i<c.selected.size();++i){
				const auto id=imageRead32(data+8+i*4);
				if((i<c.count)!=bool(id)){ return false; }
				c.selected[i]=id;
			}
		}else{
			if(kind>5 || data[5]>32 || data[6]>1 || data[7]){ return false; }
			auto& e=c.edit;
			e.kind=static_cast<HistoryEditKind>(kind); e.nameLength=data[5]; e.protection=data[6]!=0;
			e.id=imageRead32(data+8); e.evict=imageRead32(data+12); std::copy_n(data+16,32,e.name.begin());
			if(!e.id || !history_edit_detail::validName(e) || (kind!=0 && kind!=2 && e.nameLength) ||
				(kind!=1 && e.protection) || (kind!=4 && e.evict)){ return false; }
		}
		out=c;
		return true;
	}
};
}

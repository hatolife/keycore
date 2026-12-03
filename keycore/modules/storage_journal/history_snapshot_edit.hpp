#pragma once
#include "history_snapshot.hpp"
namespace keycore {
enum class HistoryEditKind { Rename, SetProtection, DuplicateProfile, SelectProfile, RestoreHistory, Remove };
enum class HistoryEditStatus { Invalid, Conflict, Protected, CapacityExceeded, SelectionRequired, Unchanged, Ready };
struct HistoryEditRequest {
	HistoryEditKind kind=HistoryEditKind::Rename;
	std::uint32_t id=0,evict=0;
	bool protection=false;
	std::uint8_t nameLength=0;
	std::array<std::uint8_t,32> name{};
};
namespace history_edit_detail {
// 新規名称はUTF-8の正規符号化と制御文字の不存在を検査する。機密性と表示時のエスケープは上位層が担当する。
inline bool validName(const HistoryEditRequest& r){
	if(r.nameLength>r.name.size() || !history_snapshot_detail::zero(r.name.data()+r.nameLength,r.name.size()-r.nameLength)){ return false; }
	for(std::size_t i=0;i<r.nameLength;){
		std::uint32_t code=r.name[i++],minimum=0; unsigned rest=0;
		if(code>=0xc2 && code<=0xdf){ code&=0x1f; minimum=0x80; rest=1; }
		else if(code>=0xe0 && code<=0xef){ code&=0x0f; minimum=0x800; rest=2; }
		else if(code>=0xf0 && code<=0xf4){ code&=0x07; minimum=0x10000; rest=3; }
		else if(code>=0x80){ return false; }
		if(rest>r.nameLength-i){ return false; }
		while(rest--){ const auto b=r.name[i++]; if((b&0xc0)!=0x80){ return false; } code=(code<<6)|(b&0x3f); }
		if(code<minimum || code>0x10ffff || (code>=0xd800 && code<=0xdfff) || code<0x20 || (code>=0x7f && code<=0x9f)){ return false; }
	}
	return true;
}
}
// 現在の正規画像から保存候補だけを生成する。確認の単回消費、同一個体/接続、認証、物理許可、RAMとFlashの原子的反映は上位層の責務とする。
template<class Snapshot> class HistorySnapshotEdit {
	using S=HistoryEditStatus;
	using E=HistoryEditKind;
	using K=HistoryEntryKind;
	using Payload=typename Snapshot::Payload;
	static std::size_t find(const Snapshot& s,std::uint32_t id){ for(std::size_t i=0;i<s.count;++i){ if(s.entries[i].info.id==id){ return i; } } return s.count; }
	static std::size_t active(const Snapshot& s){ for(std::size_t i=0;i<s.count;++i){ if(s.entries[i].info.active){ return i; } } return s.count; }
	static std::size_t count(const Snapshot& s,K kind){ std::size_t n=0; for(std::size_t i=0;i<s.count;++i){ if(s.entries[i].info.kind==kind){ ++n; } } return n; }
	static std::uint32_t nextId(const Snapshot& s){ auto id=s.revision; for(std::size_t i=0;i<s.count;++i){ id=std::max(id,s.entries[i].info.id); } if(id==UINT32_MAX){ return 0; } return id+1; }
	static bool removable(const HistoryResizeEntry& e){ return !e.active && !e.protectedEntry && !e.recoveryRequired; }
	static void removeAt(Snapshot& s,std::size_t i){ for(;i+1<s.count;++i){ s.entries[i]=s.entries[i+1]; } --s.count; }
	static S restore(Snapshot& s,const HistoryEditRequest& r,std::size_t index){
		const auto a=active(s);
		if(a==s.count || s.entries[index].info.kind!=K::History){ return S::Invalid; }
		if(s.entries[a].image==s.entries[index].image){ if(r.evict){ return S::Invalid; } return S::Unchanged; }
		if(s.entries[a].info.protectedEntry || s.entries[a].info.recoveryRequired){ return S::Protected; }
		const auto id=nextId(s);
		if(!id){ return S::CapacityExceeded; }
		if(count(s,K::History)>=s.limits.history || s.count>=s.entries.size()){
			if(!r.evict){ return S::SelectionRequired; }
			const auto e=find(s,r.evict);
			if(e==s.count || e==index || s.entries[e].info.kind!=K::History){ return S::Invalid; }
			if(!removable(s.entries[e].info)){ return S::Protected; }
			removeAt(s,e);
		}else if(r.evict){ return S::Invalid; }
		const auto old=active(s),target=find(s,r.id);
		if(old==s.count || target==s.count || s.count>=s.entries.size()){ return S::Invalid; }
		auto& prior=s.entries[s.count++]; prior=s.entries[old]; prior.info={id,K::History,false,false,false};
		s.entries[old].image=s.entries[target].image;
		return S::Ready;
	}
public:
	// scratchは作業領域とする。Ready以外ではcandidateを変更しない。現在画像と出力の別領域を要求する。
	template<class Validator> static S build(const Payload& expected,Snapshot& scratch,std::uint32_t board,std::uint32_t revision,const HistoryCapacityGeometry& g,const HistoryEditRequest& r,Payload& candidate,Validator validator){
		if(&expected==&candidate || !r.id || !scratch.decode(expected,board,g,validator)){ return S::Invalid; }
		if(scratch.revision!=revision){ return S::Conflict; }
		if(r.kind!=E::RestoreHistory && r.evict){ return S::Invalid; }
		if(r.kind!=E::SetProtection && r.protection){ return S::Invalid; }
		if(!history_edit_detail::validName(r) || ((r.kind!=E::Rename && r.kind!=E::DuplicateProfile) && r.nameLength)){ return S::Invalid; }
		const auto i=find(scratch,r.id);
		if(i==scratch.count){ return S::Conflict; }
		auto& e=scratch.entries[i];
		switch(r.kind){
		case E::Rename: {
			if(e.nameLength==r.nameLength && e.name==r.name){ return S::Unchanged; }
			e.nameLength=r.nameLength; e.name=r.name;
			break;
		}
		case E::SetProtection: {
			if(e.info.protectedEntry==r.protection){ return S::Unchanged; }
			e.info.protectedEntry=r.protection;
			break;
		}
		case E::DuplicateProfile: {
			if(!r.nameLength){ return S::Invalid; }
			const auto id=nextId(scratch);
			if(!id || count(scratch,K::Profile)>=scratch.limits.profiles || scratch.count>=scratch.entries.size()){ return S::CapacityExceeded; }
			auto& next=scratch.entries[scratch.count++]; next=e; next.info={id,K::Profile,false,false,false}; next.nameLength=r.nameLength; next.name=r.name;
			break;
		}
		case E::SelectProfile: {
			if(e.info.kind!=K::Profile){ return S::Invalid; }
			if(e.info.active){ return S::Unchanged; }
			scratch.entries[active(scratch)].info.active=false; e.info.active=true;
			break;
		}
		case E::RestoreHistory: {
			const auto result=restore(scratch,r,i);
			if(result!=S::Ready){ return result; }
			break;
		}
		case E::Remove: {
			if(!removable(e.info)){ return S::Protected; }
			removeAt(scratch,i);
			break;
		}
		default: { return S::Invalid; }
		}
		if(scratch.revision==UINT32_MAX){ return S::CapacityExceeded; }
		++scratch.revision;
		if(!scratch.encode(candidate,board,g,validator)){ return S::Invalid; }
		return S::Ready;
	}
};
}

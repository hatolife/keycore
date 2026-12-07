#pragma once
#include "history_snapshot.hpp"
namespace keycore {
enum class HistoryEditKind { Rename, SetProtection, DuplicateProfile, SelectProfile, RestoreHistory, Remove, MigrateFormat=7, DowngradeFormat=8 };
enum class HistoryEditStatus { Invalid, Conflict, Protected, CapacityExceeded, SelectionRequired, Unchanged, Ready };
struct HistoryEditRequest {
	HistoryEditKind kind=HistoryEditKind::Rename;
	std::uint32_t id=0,evict=0;
	bool protection=false;
	std::uint8_t nameLength=0;
	std::array<std::uint8_t,32> name{};
};
namespace history_edit_detail {
// 保存画像と同じ名称検証を使用する。
inline bool validName(const HistoryEditRequest& r){ return history_snapshot_detail::validName(r.name,r.nameLength); }
}
// 現在の正規画像から保存候補だけを生成する。確認の単回消費、同一個体/接続、認証、物理許可、RAMとFlashの原子的反映は上位層の責務とする。
template<class Snapshot,class ImagePolicy> class HistoryEditPlan {
	using S=HistoryEditStatus;
	using E=HistoryEditKind;
	using K=HistoryEntryKind;
	static std::size_t find(const Snapshot& s,std::uint32_t id){ for(std::size_t i=0;i<s.count;++i){ if(s.entries[i].info.id==id){ return i; } } return s.count; }
	static std::size_t active(const Snapshot& s){ for(std::size_t i=0;i<s.count;++i){ if(s.entries[i].info.active){ return i; } } return s.count; }
	static std::size_t count(const Snapshot& s,K kind){ std::size_t n=0; for(std::size_t i=0;i<s.count;++i){ if(s.entries[i].info.kind==kind){ ++n; } } return n; }
	static std::uint32_t nextId(const Snapshot& s){ auto id=s.revision; for(std::size_t i=0;i<s.count;++i){ id=std::max(id,s.entries[i].info.id); } if(id==UINT32_MAX){ return 0; } return id+1; }
	static bool removable(const HistoryResizeEntry& e){ return !e.active && !e.protectedEntry && !e.recoveryRequired; }
	static void removeAt(Snapshot& s,std::size_t i){ for(;i+1<s.count;++i){ s.entries[i]=s.entries[i+1]; } --s.count; }
	static S restore(Snapshot& s,const HistoryEditRequest& r,std::size_t index){
		const auto a=active(s);
		if(a==s.count || s.entries[index].info.kind!=K::History){ return S::Invalid; }
		if(ImagePolicy::equal(s.entries[a],s.entries[index])){ if(r.evict){ return S::Invalid; } return S::Unchanged; }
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
		ImagePolicy::assign(s.entries[old],s.entries[target]);
		return S::Ready;
	}
public:
	// 全検証済みの作業ビューに共通の編集規則を適用する。永続画像は変更しない。
	static S apply(Snapshot& scratch,std::uint32_t revision,const HistoryEditRequest& r){
		if(!r.id){ return S::Invalid; }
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
		return S::Ready;
	}
};
// 旧固定長形式の公開APIと編集規則を維持する。
template<class Snapshot> class HistorySnapshotEdit {
	using S=HistoryEditStatus;
	using Payload=typename Snapshot::Payload;
	struct ImagePolicy {
		static bool equal(const typename Snapshot::Entry& a,const typename Snapshot::Entry& b){ return a.image==b.image; }
		static void assign(typename Snapshot::Entry& a,const typename Snapshot::Entry& b){ a.image=b.image; }
	};
public:
	template<class Validator> static S build(const Payload& expected,Snapshot& scratch,std::uint32_t board,std::uint32_t revision,const HistoryCapacityGeometry& g,const HistoryEditRequest& r,Payload& candidate,Validator validator){
		if(&expected==&candidate || !r.id || !scratch.decode(expected,board,g,validator)){ return S::Invalid; }
		const auto status=HistoryEditPlan<Snapshot,ImagePolicy>::apply(scratch,revision,r);
		if(status!=S::Ready){ return status; }
		return scratch.encode(candidate,board,g,validator)?S::Ready:S::Invalid;
	}
};
}

#pragma once
#include <history_snapshot_edit.hpp>
namespace keycore {
enum class HistoryImportStatus { Invalid, Conflict, Protected, CapacityExceeded, Unchanged, Ready };
// 復号・完全性確認済みのKCHから保存候補を生成する。認証・差分確認・保存予約は上位層の責務とする。
template<class Snapshot> class HistorySnapshotImport {
	using S=HistoryImportStatus;
	using Entry=typename Snapshot::Entry;
	using Payload=typename Snapshot::Payload;
	static bool same(const Entry& a,const Entry& b){
		return a.info.kind==b.info.kind && a.info.active==b.info.active && a.info.protectedEntry==b.info.protectedEntry && a.info.recoveryRequired==b.info.recoveryRequired && a.nameLength==b.nameLength && a.name==b.name && a.image==b.image;
	}
	static bool required(const Entry& e){ return e.info.active || e.info.protectedEntry || e.info.recoveryRequired; }
	static bool valid(const Snapshot& s,std::uint32_t board,const HistoryCapacityGeometry& g){
		if(!s.count || s.count>s.entries.size()){ return false; }
		for(std::size_t i=0;i<s.count;++i){
			HistoryEditRequest r; r.nameLength=s.entries[i].nameLength; r.name=s.entries[i].name;
			if(!history_edit_detail::validName(r)){ return false; }
		}
		return s.board==board && g.imageBytes==std::tuple_size<typename Snapshot::Image>::value;
	}
	static std::size_t find(const Snapshot& s,std::uint32_t id){ for(std::size_t i=0;i<s.count;++i){ if(s.entries[i].info.id==id){ return i; } } return s.count; }
	static std::uint32_t lastId(const Snapshot& s){ auto id=s.revision; for(std::size_t i=0;i<s.count;++i){ id=std::max(id,s.entries[i].info.id); } return id; }
	static bool identical(const Snapshot& a,const Snapshot& b){
		if(a.count!=b.count || a.limits.history!=b.limits.history || a.limits.profiles!=b.limits.profiles){ return false; }
		for(std::size_t i=0;i<a.count;++i){ if(a.entries[i].info.id!=b.entries[i].info.id || !same(a.entries[i],b.entries[i])){ return false; } }
		return true;
	}
	template<class Validator> static S finish(const Snapshot& current,Snapshot& scratch,Payload& out,std::uint32_t board,const HistoryCapacityGeometry& g,Validator validator){
		if(identical(current,scratch)){ return S::Unchanged; }
		if(current.revision==UINT32_MAX || !scratch.valid(board,g,validator)){ return S::CapacityExceeded; }
		scratch.revision=current.revision+1;
		return scratch.encode(out,board,g,validator)?S::Ready:S::Invalid;
	}
public:
	// 作業領域は別のSnapshotを指定する。失敗時も現在・入力・出力画像を変更しない。
	// 全体取込では現用・保護・復帰必須項目を完全一致で保持し、新しい項目だけローカルIDを割り当てる。
	template<class Validator> static S whole(const Snapshot& current,const Snapshot& incoming,Snapshot& scratch,Payload& out,std::uint32_t board,std::uint32_t revision,const HistoryCapacityGeometry& g,Validator validator){
		if(&scratch==&current || &scratch==&incoming || !valid(current,board,g) || !valid(incoming,board,g) || !current.valid(board,g,validator) || !incoming.valid(board,g,validator)){ return S::Invalid; }
		if(current.revision!=revision){ return S::Conflict; }
		scratch=incoming; scratch.revision=current.revision;
		std::array<bool,std::tuple_size<decltype(Snapshot::entries)>::value> matched{};
		auto id=lastId(current);
		for(std::size_t i=0;i<incoming.count;++i){
			auto& e=scratch.entries[i]; bool found=false;
			for(std::size_t j=0;j<current.count;++j){
				if(!matched[j] && same(current.entries[j],e)){ matched[j]=true; e.info.id=current.entries[j].info.id; found=true; break; }
			}
			if(found){ continue; }
			if(e.info.active || e.info.recoveryRequired){ return S::Protected; }
			if(id==UINT32_MAX){ return S::CapacityExceeded; }
			e.info.id=++id;
		}
		for(std::size_t i=0;i<current.count;++i){ if(required(current.entries[i]) && !matched[i]){ return S::Protected; } }
		return finish(current,scratch,out,board,g,validator);
	}
	// 単一世代は現用化せず、指定された同種の未保護項目だけを上書きする。target=0は空き枠への追加。
	template<class Validator> static S single(const Snapshot& current,const Snapshot& incoming,std::uint32_t source,std::uint32_t target,Snapshot& scratch,Payload& out,std::uint32_t board,std::uint32_t revision,const HistoryCapacityGeometry& g,Validator validator){
		if(&scratch==&current || &scratch==&incoming || !source || !valid(current,board,g) || !valid(incoming,board,g) || !current.valid(board,g,validator) || !incoming.valid(board,g,validator)){ return S::Invalid; }
		if(current.revision!=revision){ return S::Conflict; }
		const auto i=find(incoming,source);
		if(i==incoming.count){ return S::Conflict; }
		return singleEntry(current,incoming.entries[i],incoming.board,target,scratch,out,board,revision,g,validator);
	}
	// 単一項目だけを収録したバックアップにも対応する。入力項目は作業領域と別の寿命を持つこと。
	template<class Validator> static S singleEntry(const Snapshot& current,const Entry& e,std::uint32_t sourceBoard,std::uint32_t target,Snapshot& scratch,Payload& out,std::uint32_t board,std::uint32_t revision,const HistoryCapacityGeometry& g,Validator validator){
		HistoryEditRequest name; name.nameLength=e.nameLength; name.name=e.name;
		if(&scratch==&current || sourceBoard!=board || !e.info.id || !valid(current,board,g) || !current.valid(board,g,validator) || !history_edit_detail::validName(name) || !validator(board,e.image.data(),e.image.size())){ return S::Invalid; }
		for(const auto& slot:scratch.entries){ if(&slot==&e){ return S::Invalid; } }
		if(e.info.kind!=HistoryEntryKind::Profile && (e.info.kind!=HistoryEntryKind::History || e.info.active)){ return S::Invalid; }
		if(current.revision!=revision){ return S::Conflict; }
		if(e.info.recoveryRequired){ return S::Protected; }
		scratch=current;
		if(target){
			const auto j=find(current,target);
			if(j==current.count || current.entries[j].info.kind!=e.info.kind){ return S::Conflict; }
			if(required(current.entries[j])){ return S::Protected; }
			scratch.entries[j]=e; scratch.entries[j].info.id=target; scratch.entries[j].info.active=false;
		}else{
			const auto id=lastId(current);
			if(id==UINT32_MAX || scratch.count==scratch.entries.size()){ return S::CapacityExceeded; }
			auto& next=scratch.entries[scratch.count++]; next=e; next.info.id=id+1; next.info.active=false;
		}
		return finish(current,scratch,out,board,g,validator);
	}
};
}

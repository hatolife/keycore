#pragma once
#include <history_compact_backup_entry.hpp>
#include <history_snapshot_import.hpp>
namespace keycore {
// 復号・完全性確認済み画像からKCH v2の候補を作る。認証・承認・保存は上位層が担当する。
template<class Codec> class HistoryCompactImport {
	using S=HistoryImportStatus;
	using View=typename Codec::View;
	using Entry=typename Codec::Entry;
	using Payload=typename Codec::Payload;
	static bool bytes(const std::uint8_t* a,const std::uint8_t* b,std::size_t n){ return !n || std::equal(a,a+n,b); }
	static bool same(const Entry& a,const Entry& b){
		return a.info.kind==b.info.kind && a.info.active==b.info.active && a.info.protectedEntry==b.info.protectedEntry && a.info.recoveryRequired==b.info.recoveryRequired && a.nameLength==b.nameLength && a.name==b.name && a.danceSize==b.danceSize && a.extensionsSize==b.extensionsSize && bytes(a.keymap,b.keymap,Codec::KeymapSize) && bytes(a.dance,b.dance,a.danceSize) && bytes(a.extensions,b.extensions,a.extensionsSize);
	}
	static bool required(const Entry& e){ return e.info.active || e.info.protectedEntry || e.info.recoveryRequired; }
	static std::uint32_t lastId(const View& v){ auto id=v.revision; for(std::size_t i=0;i<v.count;++i){ id=std::max(id,v.entries[i].info.id); } return id; }
	static S finish(const Codec& codec,std::uint32_t board,const HistoryCapacityGeometry& geometry,View& v,InputExtensionsConfig& scratch,Payload& candidate){
		if(v.revision==UINT32_MAX){ return S::CapacityExceeded; }
		++v.revision; const auto n=codec.measure(board,geometry,v,scratch);
		if(!n || n>candidate.size()){ return S::CapacityExceeded; }
		return codec.encode(board,geometry,v,scratch,candidate)?S::Ready:S::Invalid;
	}
public:
	using Backup=HistoryCompactBackupEntry<Codec>;
	// 内部で生成した候補を再検証する。現用・保護・復帰必須を同じIDと全設定で保持する。
	static bool prepared(const Codec& codec,const Payload& current,const Payload& candidate,std::uint32_t board,const HistoryCapacityGeometry& geometry,InputExtensionsConfig& scratch){
		View base{},next{};
		if(!codec.decode(board,geometry,current,scratch,base) || !codec.decode(board,geometry,candidate,scratch,next) || base.revision==UINT32_MAX || next.revision!=base.revision+1){ return false; }
		for(std::size_t i=0;i<base.count;++i){
			const auto& e=base.entries[i]; if(!required(e)){ continue; }
			bool found=false; for(std::size_t j=0;j<next.count;++j){ const auto& n=next.entries[j]; if(e.info.id==n.info.id && same(e,n)){ found=true; break; } }
			if(!found){ return false; }
		}
		for(std::size_t i=0;i<next.count;++i){
			const auto& e=next.entries[i]; if(!e.info.active && !e.info.recoveryRequired){ continue; }
			bool found=false; for(std::size_t j=0;j<base.count;++j){ const auto& b=base.entries[j]; if(e.info.id==b.info.id && same(e,b)){ found=true; break; } }
			if(!found){ return false; }
		}
		return true;
	}
	// KCE v1/v2は同種の未保護項目へ上書きするか、空き枠へ新IDで追加する。現用化しない。
	template<class Bytes> static S single(const Codec& codec,const Payload& current,const Bytes& incoming,std::uint32_t target,std::uint32_t board,std::uint32_t revision,const HistoryCapacityGeometry& geometry,InputExtensionsConfig& scratch,Payload& candidate){
		View v{}; Entry e{};
		if(&current==&candidate || !codec.decode(board,geometry,current,scratch,v) || !Backup::decode(codec,board,incoming,scratch,e)){ return S::Invalid; }
		if(v.revision!=revision){ return S::Conflict; }
		if(e.info.recoveryRequired){ return S::Protected; }
		e.info.active=false;
		if(target){
			std::size_t i=0; for(;i<v.count;++i){ if(v.entries[i].info.id==target){ break; } }
			if(i==v.count || v.entries[i].info.kind!=e.info.kind){ return S::Conflict; }
			if(required(v.entries[i])){ return S::Protected; }
			if(same(v.entries[i],e)){ return S::Unchanged; }
			e.info.id=target; v.entries[i]=e;
		}else{
			const auto id=lastId(v);
			if(id==UINT32_MAX || v.count==v.entries.size()){ return S::CapacityExceeded; }
			e.info.id=id+1; v.entries[v.count++]=e;
		}
		return finish(codec,board,geometry,v,scratch,candidate);
	}
	// KCH v1/v2全体の置換では現用・保護・復帰必須項目を完全一致で保持する。入力IDだけで同一とみなさない。
	static S whole(const Codec& codec,const Payload& current,const Payload& incoming,std::uint32_t board,std::uint32_t revision,const HistoryCapacityGeometry& geometry,InputExtensionsConfig& scratch,Payload& candidate){
		View base{},v{};
		if(&current==&candidate || &incoming==&candidate || !codec.decode(board,geometry,current,scratch,base)){ return S::Invalid; }
		if(!(incoming[3]==1?codec.viewLegacy(board,geometry,incoming,scratch,v):codec.decode(board,geometry,incoming,scratch,v))){ return S::Invalid; }
		if(base.revision!=revision){ return S::Conflict; }
		std::array<bool,std::tuple_size<decltype(View::entries)>::value> matched{}; auto id=lastId(base);
		for(std::size_t i=0;i<v.count;++i){
			auto& e=v.entries[i]; bool found=false;
			for(std::size_t j=0;j<base.count;++j){ if(!matched[j] && same(base.entries[j],e)){ matched[j]=true; e.info.id=base.entries[j].info.id; found=true; break; } }
			if(found){ continue; }
			if(e.info.active || e.info.recoveryRequired){ return S::Protected; }
			if(id==UINT32_MAX){ return S::CapacityExceeded; } e.info.id=++id;
		}
		for(std::size_t i=0;i<base.count;++i){ if(required(base.entries[i]) && !matched[i]){ return S::Protected; } }
		bool identical=base.count==v.count && base.limits.history==v.limits.history && base.limits.profiles==v.limits.profiles;
		for(std::size_t i=0;identical && i<v.count;++i){ identical=base.entries[i].info.id==v.entries[i].info.id && same(base.entries[i],v.entries[i]); }
		if(identical){ return S::Unchanged; }
		v.revision=base.revision;
		return finish(codec,board,geometry,v,scratch,candidate);
	}
};
}

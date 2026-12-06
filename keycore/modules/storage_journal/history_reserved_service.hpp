#pragma once
#include <history_bank_flash.hpp>
#include <history_backup_entry.hpp>
#include <history_manager.hpp>
#include <reserved_flash.hpp>
namespace keycore {
// 共有排他を各段階で取り直し、物理操作を1回に制限する履歴用サービス。Portは信頼済みの候補専用ポートとする。
template<class Snapshot,std::size_t Page,std::size_t Sector,class Port,std::size_t LegacyImageBytes=std::tuple_size<typename Snapshot::Image>::value> class HistoryReservedService {
	using Flash=HistoryBankFlash<Page,Sector,Port>;
	using Store=HistoryStore<Snapshot,Page,Sector,Flash,LegacyImageBytes>;
	using Manager=HistoryManagerResize<Snapshot,Store>;
public:
	using R=HistoryStoreResult;
	using View=typename Manager::View;
	using Payload=typename Snapshot::Payload;
	using LegacyImage=typename Store::LegacyImage;
private:
	Port& port_;
	const HistoryCapacityGeometry geometry_;
	Flash flash_;
	Store store_;
	Manager manager_;
	typename Store::LegacyJournal legacyJournal_;
	bool active_=false,faulted_=false;
	R state_=R::Idle;
	R finish(R r){ state_=r; return r; }
	bool enter(){
		if(active_ || faulted_ || !port_.onCore0()){ return false; }
		const auto result=port_.enter();
		if(result==FlashEnter::Acquired){ active_=true; return true; }
		if(result!=FlashEnter::Busy){ faulted_=true; }
		return false;
	}
	bool leave(){ active_=false; if(!port_.leave()){ faulted_=true; return false; } return true; }
	// 排他区間中に例外が外へ出ないことを上位層の契約とする。
	struct Lease { HistoryReservedService& owner; ~Lease(){ if(owner.active_){ owner.leave(); } } };
	template<class Operation> R write(Operation operation){
		if(!enter()){ store_.abort(); manager_.cancel(); return finish(R::StorageError); }
		Lease lease{*this}; const auto r=operation();
		if(!leave()){ store_.abort(); manager_.cancel(); if(r==R::Saved || r==R::CommitUncertain){ return finish(R::CommitUncertain); } return finish(R::StorageError); }
		return finish(r);
	}
public:
	HistoryReservedService(Port& port,HistoryCapacityGeometry geometry):port_(port),geometry_(geometry),flash_(port,Store::LegacyJournal::slotBytes(),Store::bankBytes(),geometry,{0,View::MaxEntries}),store_(flash_),manager_(store_){}
	HistoryReservedService(const HistoryReservedService&)=delete;
	HistoryReservedService& operator=(const HistoryReservedService&)=delete;
	bool faulted() const{ return faulted_; }
	bool pending() const{ return store_.pending(); }
	R state() const{ return state_; }
	void cancel(){ manager_.cancel(); if(pending()){ store_.abort(); finish(R::Aborted); } }
	// 起動時の読取り専用区間はボードのboot_restoreコールバックでのみ使用する。
	template<class Validator> bool bootLoad(Snapshot& out,std::uint32_t board,Validator validator){ return !active_ && !faulted_ && !pending() && store_.load(out,board,geometry_,validator); }
	// 起動時は読み取りだけ。旧画像の変換はRAM内で完結する。
	template<class Validator,class Converter> HistoryBootSource bootProbe(Snapshot& scratch,LegacyImage& image,std::uint32_t board,HistoryLimits limits,Validator validator,Converter convert){
		if(active_ || faulted_ || pending()){ return HistoryBootSource::Invalid; }
		auto old=flash_.legacy(); return store_.probe(legacyJournal_,old,scratch,image,board,limits,geometry_,validator,convert);
	}
	template<class Validator,class Converter,class Guard> R beginActiveSave(Snapshot& scratch,LegacyImage& oldImage,const typename Snapshot::Image& image,std::uint32_t board,HistoryLimits limits,HistoryBootSource expected,std::uint32_t revision,Validator validator,Converter convert,Guard guard){
		if(pending() || state_==R::CommitUncertain){ return R::Conflict; }
		manager_.cancel(); auto old=flash_.legacy();
		return write([&](){ return store_.beginActiveSave(legacyJournal_,old,scratch,oldImage,image,board,limits,expected,revision,geometry_,validator,convert,guard); });
	}
	template<class Validator,class ReadGuard> bool prepare(Snapshot& scratch,Payload& image,std::uint32_t board,HistoryResizeContext context,HistoryLimits requested,const std::uint32_t* selected,std::size_t selectedCount,View& view,Validator validator,ReadGuard readGuard){
		view={}; manager_.cancel();
		if(pending() || state_==R::CommitUncertain || !enter()){ return false; }
		Lease lease{*this}; const bool ok=manager_.prepare(scratch,image,board,context,geometry_,requested,selected,selectedCount,view,validator,readGuard);
		if(!leave() || !ok){ view={}; manager_.cancel(); return false; }
		return true;
	}
	template<class Validator,class Guard> R beginMigration(Snapshot& scratch,std::uint32_t board,HistoryLimits limits,Validator validator,Guard guard){
		if(pending() || state_==R::CommitUncertain){ return R::Conflict; }
		manager_.cancel(); auto old=flash_.legacy();
		return write([&](){ return store_.beginMigration(legacyJournal_,old,scratch,board,limits,geometry_,validator,guard); });
	}
	// 旧画像用の呼出し側作業領域を使い、変換後の固定長画像を原子的に保存する。
	template<class Validator,class Converter,class Guard> R beginMigrationConverted(Snapshot& scratch,LegacyImage& image,std::uint32_t board,HistoryLimits limits,Validator validator,Converter convert,Guard guard){
		if(pending() || state_==R::CommitUncertain){ return R::Conflict; }
		manager_.cancel(); auto old=flash_.legacy();
		return write([&](){ return store_.beginMigrationConverted(legacyJournal_,old,scratch,image,board,limits,geometry_,validator,convert,guard); });
	}
	template<class Validator,class Guard> R confirm(Snapshot& scratch,Payload& image,Payload& candidate,std::uint32_t board,HistoryResizeContext context,HistoryLimits requested,const std::uint32_t* selected,std::size_t selectedCount,std::uint64_t proposal,bool confirmed,Validator validator,Guard guard){
		if(pending() || state_==R::CommitUncertain){ return R::Conflict; }
		return write([&](){ return manager_.confirm(scratch,image,candidate,board,context,geometry_,requested,selected,selectedCount,proposal,confirmed,validator,guard); });
	}
	// 暗号化バックアップ・確定画像照合の内部専用。共有Coordinatorの読取り排他と権限確認を上位で要求する。
	// RAM候補は参照せず、読戻し・全画像検証・改訂照合後だけ確定画像を返す。平文の永続保存は行わない。
	template<class Validator,class ReadGuard> bool readCommitted(Snapshot& scratch,Payload& out,std::uint32_t board,HistoryResizeContext context,Validator validator,ReadGuard readGuard){
		out.fill(0);
		if(!context.device || !context.session || !context.revision || pending() || state_==R::CommitUncertain || !readGuard() || !enter()){ return false; }
		Lease lease{*this};
		const bool ok=store_.inspectCommitted(scratch,board,geometry_,validator,[&](const Payload& committed){
			if(scratch.revision!=context.revision || !readGuard()){ return false; }
			out=committed; return true;
		});
		if(!leave() || !ok || !readGuard()){ out.fill(0); return false; }
		return true;
	}
	// 選択された確定世代を直接KCEへ変換する。全履歴用の出力バッファは不要。
	template<class Validator,class ReadGuard> bool readCommittedEntry(Snapshot& scratch,typename HistoryBackupEntry<Snapshot>::Bytes& out,std::uint32_t board,HistoryResizeContext context,std::uint32_t id,Validator validator,ReadGuard readGuard){
		out.fill(0);
		if(!id || !context.device || !context.session || !context.revision || pending() || state_==R::CommitUncertain || !readGuard() || !enter()){ return false; }
		Lease lease{*this};
		const bool ok=store_.inspectCommitted(scratch,board,geometry_,validator,[&](const Payload&){
			return scratch.revision==context.revision && readGuard() && HistoryBackupEntry<Snapshot>::encode(scratch,id,board,geometry_,out,validator);
		});
		if(!leave() || !ok || !readGuard()){ out.fill(0); return false; }
		return true;
	}
	// 選択された確定設定画像だけを返す。管理情報や全履歴の出力バッファは作らない。
	template<class Validator,class ReadGuard> bool readCommittedImage(Snapshot& scratch,std::uint8_t* out,std::size_t capacity,std::uint32_t board,HistoryResizeContext context,std::uint32_t id,Validator validator,ReadGuard readGuard){
		constexpr std::size_t bytes=std::tuple_size<typename Snapshot::Image>::value;
		if(!out || capacity<bytes){ return false; }
		std::fill_n(out,bytes,0);
		if(!id || !context.device || !context.session || !context.revision || pending() || state_==R::CommitUncertain || !readGuard() || !enter()){ return false; }
		Lease lease{*this};
		const bool ok=store_.inspectCommitted(scratch,board,geometry_,validator,[&](const Payload&){
			if(scratch.revision!=context.revision || !readGuard()){ return false; }
			for(std::size_t i=0;i<scratch.count;++i){ const auto& e=scratch.entries[i]; if(e.info.id==id){ std::copy(e.image.begin(),e.image.end(),out); return true; } }
			return false;
		});
		if(!leave() || !ok || !readGuard()){ std::fill_n(out,bytes,0); return false; }
		return true;
	}
	// 一覧・個別編集は外側タスクの共有Flash排他区間から実行する。
	template<class Validator,class ReadGuard> bool listCommitted(Snapshot& scratch,std::uint32_t board,HistoryResizeContext context,View& view,Validator validator,ReadGuard readGuard){
		view={};
		if(pending() || state_==R::CommitUncertain || !readGuard() || !enter()){ return false; }
		Lease lease{*this}; const bool ok=manager_.listCommitted(scratch,board,context,geometry_,view,validator,readGuard);
		if(!leave() || !ok || !readGuard()){ view={}; return false; }
		return true;
	}
	template<class Validator,class ReadGuard> bool prepareEdit(Snapshot& scratch,Payload& image,std::uint32_t board,HistoryResizeContext context,const HistoryEditRequest& request,HistoryEditStatus& status,std::uint64_t& proposal,Validator validator,ReadGuard readGuard){
		status=HistoryEditStatus::Invalid; proposal=0; manager_.cancel();
		if(pending() || state_==R::CommitUncertain || !readGuard() || !enter()){ return false; }
		Lease lease{*this}; const bool ok=manager_.prepareEdit(scratch,image,board,context,geometry_,request,status,proposal,validator,readGuard);
		if(!leave() || !ok || !readGuard()){ status=HistoryEditStatus::Invalid; proposal=0; manager_.cancel(); return false; }
		return true;
	}
	// 現用画像変更時は呼出し側でRAM反映の整合性も保証する。確認だけでは物理書込みを開始しない。
	template<class Validator,class Guard> R confirmEdit(Snapshot& scratch,Payload& image,Payload& candidate,std::uint32_t board,HistoryResizeContext context,const HistoryEditRequest& request,std::uint64_t proposal,bool confirmed,Validator validator,Guard guard){
		if(pending() || state_==R::CommitUncertain){ manager_.cancel(); return R::Conflict; }
		return write([&](){ return manager_.confirmEdit(scratch,image,candidate,board,context,geometry_,request,proposal,confirmed,validator,guard); });
	}
	// 製品向け省RAM経路。外部の全画像バッファを要求しない。
	template<class Validator,class ReadGuard> bool prepareCompact(Snapshot& scratch,std::uint32_t board,HistoryResizeContext context,HistoryLimits requested,const std::uint32_t* selected,std::size_t selectedCount,View& view,Validator validator,ReadGuard readGuard){
		view={}; manager_.cancel();
		if(pending() || state_==R::CommitUncertain || !readGuard() || !enter()){ return false; }
		Lease lease{*this}; const bool ok=manager_.prepareCompact(scratch,board,context,geometry_,requested,selected,selectedCount,view,validator,readGuard);
		if(!leave() || !ok || !readGuard()){ view={}; manager_.cancel(); return false; }
		return true;
	}
	template<class Validator,class ReadGuard> bool prepareEditCompact(Snapshot& scratch,std::uint32_t board,HistoryResizeContext context,const HistoryEditRequest& request,HistoryEditStatus& status,std::uint64_t& proposal,Validator validator,ReadGuard readGuard){
		status=HistoryEditStatus::Invalid; proposal=0; manager_.cancel();
		if(pending() || state_==R::CommitUncertain || !readGuard() || !enter()){ return false; }
		Lease lease{*this}; const bool ok=manager_.prepareEditCompact(scratch,board,context,geometry_,request,status,proposal,validator,readGuard);
		if(!leave() || !ok || !readGuard()){ status=HistoryEditStatus::Invalid; proposal=0; manager_.cancel(); return false; }
		return true;
	}
	template<class Validator,class Guard> R confirmCompact(Snapshot& scratch,std::uint32_t board,HistoryResizeContext context,HistoryLimits requested,const std::uint32_t* selected,std::size_t selectedCount,std::uint64_t proposal,bool confirmed,Validator validator,Guard guard){
		if(pending() || state_==R::CommitUncertain){ manager_.cancel(); return R::Conflict; }
		return write([&](){ return manager_.confirmCompact(scratch,board,context,geometry_,requested,selected,selectedCount,proposal,confirmed,validator,guard); });
	}
	template<class Validator,class Guard> R confirmEditCompact(Snapshot& scratch,std::uint32_t board,HistoryResizeContext context,const HistoryEditRequest& request,std::uint64_t proposal,bool confirmed,Validator validator,Guard guard){
		if(pending() || state_==R::CommitUncertain){ manager_.cancel(); return R::Conflict; }
		return write([&](){ return manager_.confirmEditCompact(scratch,board,context,geometry_,request,proposal,confirmed,validator,guard); });
	}
	// HTTP/HIDコールバックからは呼ばない。外側タスクで最新証拠を取得した後に呼ぶ。
	template<class Guard> R advance(Guard guard){ if(!pending()){ return state_; } return write([&](){ return store_.advance(guard); }); }
};
}

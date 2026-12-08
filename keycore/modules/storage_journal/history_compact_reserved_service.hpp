#pragma once
#include <history_compact_store.hpp>
#include <history_bank_flash.hpp>
#include <reserved_flash.hpp>
namespace keycore {
// 既存の物理配置・共有Flash排他を使う可変長履歴サービス。旧サービスと同時に生成・利用しない。
// 起動時は既存の読取り専用区間、稼働中は共有Coordinatorによる単独予約を上位で保証する。
template<class Codec,std::size_t Page,std::size_t Sector,class Port> class HistoryCompactReservedService {
	using Flash=HistoryBankFlash<Page,Sector,Port>;
	using Store=HistoryCompactStore<Codec,Page,Sector,Flash>;
	using Journal=typename Store::Journal;
public:
	using Payload=typename Store::Payload;
	using View=typename Store::View;
	using Entry=typename Store::Entry;
	using R=HistoryStoreResult;
	using Source=CompactHistorySource;
private:
	Port& port_;
	Flash flash_;
	Journal journal_;
	typename Store::LegacyJournal legacyJournal_;
	typename Store::LegacyImage legacyKeys_{};
	Store store_;
	bool active_=false,faulted_=false;
	R state_=R::Idle;
	R finish(R r){ state_=r; return r; }
	bool enter(){
		if(active_ || faulted_ || state_==R::CommitUncertain || !port_.onCore0()){ return false; }
		const auto result=port_.enter();
		if(result==FlashEnter::Acquired){ active_=true; return true; }
		if(result!=FlashEnter::Busy){ faulted_=true; }
		return false;
	}
	bool leave(){ active_=false; if(!port_.leave()){ faulted_=true; return false; } return true; }
	struct Lease { HistoryCompactReservedService& owner; ~Lease(){ if(owner.active_){ owner.leave(); } } };
	template<class Operation> R write(Operation operation){
		if(state_==R::CommitUncertain){ return state_; }
		if(!enter()){ store_.abort(); return finish(R::StorageError); }
		Lease lease{*this}; const auto result=operation();
		if(!leave()){ store_.abort(); if(result==R::Saved || result==R::CommitUncertain){ return finish(R::CommitUncertain); } return finish(R::StorageError); }
		return finish(result);
	}
public:
	HistoryCompactReservedService(Port& port,const Codec& codec,std::uint32_t board,HistoryCapacityGeometry geometry):port_(port),flash_(port,StorageJournal<Codec::KeymapSize,Page>::slotBytes(),((Journal::slotBytes()+Sector-1)/Sector)*Sector,geometry,{0,std::tuple_size<decltype(View::entries)>::value}),store_(flash_,journal_,codec,board,geometry){}
	HistoryCompactReservedService(const HistoryCompactReservedService&)=delete;
	HistoryCompactReservedService& operator=(const HistoryCompactReservedService&)=delete;
	bool faulted() const{ return faulted_; }
	bool pending() const{ return store_.pending(); }
	R state() const{ return state_; }
	// 48KiB内のKCH v1/v2だけを読む。空状態・旧8KiBのみの導入は別経路で扱う。
	Source bootLoad(Payload& image,InputExtensionsConfig& scratch,View& view){
		view={};
		if(active_ || faulted_ || pending() || state_==R::CommitUncertain || !port_.onCore0()){ return Source::Invalid; }
		return store_.load(image,scratch,view);
	}
	// 起動時の全保存形式の判定。旧8KiBはRAM変換だけを行う。
	Source bootProbe(Payload& image,InputExtensionsConfig& scratch,View& view,HistoryLimits limits){
		view={};
		if(active_ || faulted_ || pending() || state_==R::CommitUncertain || !port_.onCore0()){ return Source::Invalid; }
		auto old=flash_.legacy(); return store_.probe(legacyJournal_,old,legacyKeys_,image,scratch,limits,view);
	}
	template<class Guard> R beginInitialize(Payload& image,InputExtensionsConfig& scratch,HistoryLimits limits,Source expected,const Entry* initial,bool confirmed,Guard guard){
		if(pending()){ return R::Conflict; }
		return write([&](){ auto old=flash_.legacy(); return store_.beginInitialize(legacyJournal_,old,legacyKeys_,image,scratch,limits,expected,initial,confirmed,guard); });
	}
	// 認証・世代確認を外側と共有排他区間内で実施し、失敗時に借用ビューを公開しない。
	template<class Guard> Source read(Payload& image,InputExtensionsConfig& scratch,View& view,Guard guard){
		view={};
		if(pending() || !guard() || !enter()){ image.fill(0); return Source::Invalid; }
		Lease lease{*this}; auto source=Source::Invalid;
		if(guard()){ source=store_.load(image,scratch,view); }
		if(!leave() || source==Source::Invalid || !guard()){ view={}; image.fill(0); return Source::Invalid; }
		return source;
	}
	// 旧8KiBも含めた現在形式を、稼働中の共有排他区間で照合する。
	template<class Guard> Source readProbe(Payload& image,InputExtensionsConfig& scratch,View& view,HistoryLimits limits,Guard guard){
		view={};
		if(pending() || !guard() || !enter()){ image.fill(0); return Source::Invalid; }
		Lease lease{*this}; auto source=Source::Invalid;
		if(guard()){ auto old=flash_.legacy(); source=store_.probe(legacyJournal_,old,legacyKeys_,image,scratch,limits,view); }
		if(!leave() || source==Source::Invalid || !guard()){ view={}; image.fill(0); return Source::Invalid; }
		return source;
	}
	template<class Guard> R beginMigration(Payload& image,InputExtensionsConfig& scratch,std::uint32_t revision,bool confirmed,Guard guard){
		if(pending()){ return R::Conflict; }
		return write([&](){ return store_.beginMigration(image,scratch,revision,confirmed,guard); });
	}
	template<class Guard> R beginDowngrade(Payload& image,InputExtensionsConfig& scratch,std::uint32_t revision,bool confirmed,Guard guard){
		if(pending()){ return R::Conflict; }
		return write([&](){ return store_.beginDowngrade(image,scratch,revision,confirmed,guard); });
	}
	template<class Guard> R beginActiveSave(Payload& current,Payload& candidate,InputExtensionsConfig& scratch,const Entry& next,std::uint32_t revision,Guard guard){
		if(pending()){ return R::Conflict; }
		return write([&](){ return store_.beginActiveSave(current,candidate,scratch,next,revision,guard); });
	}
	template<class Guard> R beginEdit(Payload& current,Payload& candidate,InputExtensionsConfig& scratch,const HistoryEditRequest& request,std::uint32_t revision,bool confirmed,Guard guard){
		if(pending()){ return R::Conflict; }
		return write([&](){ return store_.beginEdit(current,candidate,scratch,request,revision,confirmed,guard); });
	}
	template<class Guard> R beginResize(Payload& current,Payload& candidate,InputExtensionsConfig& scratch,HistoryLimits requested,const std::uint32_t* selected,std::size_t count,std::uint32_t revision,bool confirmed,Guard guard){
		if(pending()){ return R::Conflict; }
		return write([&](){ return store_.beginResize(current,candidate,scratch,requested,selected,count,revision,confirmed,guard); });
	}
	template<class Guard> R beginPreparedImport(const Payload& expected,const Payload& candidate,InputExtensionsConfig& scratch,bool confirmed,Guard guard){
		if(pending()){ return R::Conflict; }
		return write([&](){ return store_.beginPreparedImport(expected,candidate,scratch,confirmed,guard); });
	}
	void abort(){ if(pending()){ store_.abort(); finish(R::Aborted); } }
	// 一回の排他取得につき最大一回の物理操作を許し、結果不明時は再起動まで書込みを停止する。
	template<class Guard> R advance(Guard guard){ if(!pending()){ return state_; } return write([&](){ return store_.advance(guard); }); }
};
}

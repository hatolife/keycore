#pragma once
#include <keymap_image.hpp>
#include <array>
#include <algorithm>
namespace keycore {
enum class JournalLoadStatus { Valid, Uncommitted, Invalid };
enum class JournalSaveStep { Idle, Pending, Saved, Aborted, Failed, CommitUncertain };
// バックエンドは独立した2スロットを所有し、ページ単位の書き込みを提供する。
// 作業バッファをインスタンスに保持するため、組込みでは静的に確保し単一の実行文脈から使用する。
template<std::size_t N,std::size_t Page> class StorageJournal {
	static_assert(N>0 && Page>=4,"invalid journal geometry");
	static constexpr std::size_t Body=((N+12+Page-1)/Page)*Page;
	using Bytes=std::array<std::uint8_t,Body>;
	using Marker=std::array<std::uint8_t,Page>;
	struct Record { bool valid=false,blank=false; std::uint32_t generation=0; };
	Bytes body_{};
	Marker page_{};
	JournalSaveStep state_=JournalSaveStep::Idle;
	unsigned dest_=0;
	std::size_t offset_=0, eraseOffset_=0, eraseUnit_=0, verifyOffset_=0, verifyUnit_=0;
	bool erased_=false;
	static bool committed(const Marker& m){
		if(m[0]!='C' || m[1]!='M' || m[2]!='I' || m[3]!='T'){ return false; }
		for(std::size_t i=4;i<m.size();++i){ if(m[i]!=0xff){ return false; } } return true;
	}
	template<class Backend> bool read(Backend& b,unsigned slot,Record& r){
		if(!b.read(slot,Body,page_.data(),Page) || !b.read(slot,0,body_.data(),Body)){ return false; }
		const auto* p=body_.data();
		r.valid=committed(page_) && p[0]=='K' && p[1]=='C' && p[2]=='J' && p[3]==1 && imageRead32(p+8+N)==keymapCrc(p,8+N);
		r.blank=std::all_of(page_.begin(),page_.end(),[](std::uint8_t v){ return v==0xff; });
		r.generation=imageRead32(p+4); return true;
	}
	static int latest(const Record& a,const Record& b){
		if(!a.valid){ if(b.valid){ return 1; } return -1; }
		if(!b.valid){ return 0; }
		const auto delta=b.generation-a.generation;
		if(delta==0 || delta==0x80000000u){ return -2; }
		if(delta<0x80000000u){ return 1; } return 0;
	}
	JournalSaveStep finish(JournalSaveStep s){ state_=s; return s; }
	template<class Backend> bool verifyBody(Backend& b){
		for(std::size_t off=0;off<Body;off+=Page){ if(!b.read(dest_,off,page_.data(),Page) || !std::equal(page_.begin(),page_.end(),body_.begin()+off)){ return false; } }
		return true;
	}
public:
	static constexpr std::size_t slotBytes(){ return Body+Page; }
	using Payload=std::array<std::uint8_t,N>;
	bool pending() const{ return state_==JournalSaveStep::Pending; }
	JournalSaveStep saveState() const{ return state_; }
	// 予約から終了まで同じバックエンドを単独所有し、他のジャーナルからの書込みを禁止する。
	template<class Backend> bool beginSave(Backend& b,const Payload& data){
		if(pending()){ return false; }
		Record a,brec; if(!read(b,0,a) || !read(b,1,brec)){ finish(JournalSaveStep::Failed); return false; }
		const int current=latest(a,brec); if(current==-2){ finish(JournalSaveStep::Failed); return false; }
		dest_=0; std::uint32_t generation=0;
		if(current==0){ dest_=1; generation=a.generation+1; }else if(current==1){ generation=brec.generation+1; }
		body_.fill(0xff); body_[0]='K'; body_[1]='C'; body_[2]='J'; body_[3]=1;
		imageWrite32(body_.data()+4,generation); std::copy(data.begin(),data.end(),body_.begin()+8);
		imageWrite32(body_.data()+8+N,keymapCrc(body_.data(),8+N));
		offset_=0; eraseOffset_=0; eraseUnit_=0; verifyOffset_=0; verifyUnit_=0; erased_=false; finish(JournalSaveStep::Pending); return true;
	}
	void abortSave(){ if(pending()){ finish(JournalSaveStep::Aborted); } }
	// 1回の呼出しで消去または1ページの書込みだけを実施する。呼出し側は毎回新しい許可と排他を保証する。
	private:
	template<class Backend,class Guard,class Erase> JournalSaveStep advanceSaveImpl(Backend& b,Guard guard,std::size_t unit,Erase erase,std::size_t verifyUnit=0){
		if(!pending()){ return state_; }
		if(eraseUnit_ && (eraseUnit_!=unit || verifyUnit_!=verifyUnit)){ return finish(JournalSaveStep::Failed); }
		eraseUnit_=unit; verifyUnit_=verifyUnit;
		if(!guard()){ return finish(JournalSaveStep::Aborted); }
		if(!erased_){
			if(!erase(dest_,eraseOffset_)){ return finish(JournalSaveStep::Failed); }
			eraseOffset_+=unit; erased_=eraseOffset_>=slotBytes(); return state_;
		}
		if(offset_<Body){
			if(!b.program(dest_,offset_,body_.data()+offset_,Page)){ return finish(JournalSaveStep::Failed); }
			offset_+=Page; return state_;
		}
		// 大きな画像ではコミット前の全比較を複数の読取り専用段階に分ける。
		if(verifyUnit_ && verifyOffset_<Body){
			const auto limit=std::min(Body-verifyOffset_,verifyUnit_);
			for(std::size_t checked=0;checked<limit;checked+=Page){
				if(!b.read(dest_,verifyOffset_,page_.data(),Page) || !std::equal(page_.begin(),page_.end(),body_.begin()+verifyOffset_)){ return finish(JournalSaveStep::Failed); }
				verifyOffset_+=Page;
			}
			return state_;
		}
		if((!verifyUnit_ && !verifyBody(b)) || !b.read(dest_,Body,page_.data(),Page)){ return finish(JournalSaveStep::Failed); }
		for(auto v:page_){ if(v!=0xff){ return finish(JournalSaveStep::Failed); } }
		// 全データを検証した後、コミット直前に許可を再確認する。
		if(!guard()){ return finish(JournalSaveStep::Aborted); }
		page_[0]='C'; page_[1]='M'; page_[2]='I'; page_[3]='T';
		// マーカー書込み開始後の異常は新旧どちらが永続化されたか断定しない。
		if(!b.program(dest_,Body,page_.data(),Page) || !b.read(dest_,Body,page_.data(),Page) || !committed(page_) || !verifyBody(b)){ return finish(JournalSaveStep::CommitUncertain); }
		return finish(JournalSaveStep::Saved);
	}
public:
	// 従来の単一スロット消去を維持する。
	template<class Backend,class Guard> JournalSaveStep advanceSave(Backend& b,Guard guard){
		return advanceSaveImpl(b,guard,slotBytes(),[&](unsigned slot,std::size_t){ return b.erase(slot); });
	}
	// 複数セクターのバンクを1セクターずつ消去する。Backendは端数を含む最終セクターも独占する。
	template<std::size_t Sector,class Backend,class Guard> JournalSaveStep advanceSaveSectorized(Backend& b,Guard guard){
		static_assert(Sector>=Page && Sector%Page==0,"invalid sector size");
		return advanceSaveImpl(b,guard,Sector,[&](unsigned slot,std::size_t offset){ return b.eraseSector(slot,offset); });
	}
	// 読取り専用の検証段階でも次回は新しい許可を要求する。従来のAPIと混用しない。
	template<std::size_t Sector,std::size_t VerifyBytes=1024,class Backend,class Guard> JournalSaveStep advanceSaveSectorizedPrepared(Backend& b,Guard guard){
		static_assert(Sector>=Page && Sector%Page==0 && VerifyBytes>=Page && VerifyBytes%Page==0,"invalid prepared save geometry");
		return advanceSaveImpl(b,guard,Sector,[&](unsigned slot,std::size_t offset){ return b.eraseSector(slot,offset); },VerifyBytes);
	}
private:
	// 確定画像を内部の既存作業領域へ読み込む。外部Payloadを追加確保しない。
	template<class Backend> JournalLoadStatus loadSelected(Backend& b){
		using S=JournalLoadStatus;
		if(pending()){ return S::Invalid; }
		Record a,brec; if(!read(b,0,a) || !read(b,1,brec)){ return S::Invalid; }
		const int slot=latest(a,brec);
		if(slot==-1 && a.blank && brec.blank){ return S::Uncommitted; }
		if(slot<0){ return S::Invalid; }
		if(slot==0){ Record selected; if(!read(b,0,selected) || !selected.valid || selected.generation!=a.generation){ return S::Invalid; } }
		return S::Valid;
	}
public:
	// 読取り失敗・曖昧な世代・破損マーカーを未確定状態から区別する。
	template<class Backend> JournalLoadStatus loadStatus(Backend& b,Payload& out){
		const auto result=loadSelected(b);
		if(result==JournalLoadStatus::Valid){ std::copy_n(body_.begin()+8,N,out.begin()); }
		return result;
	}
	template<class Backend> bool load(Backend& b,Payload& out){ return loadStatus(b,out)==JournalLoadStatus::Valid; }
	// 予約時に保持した画像と最新確定画像の全バイトを照合する。呼出し側が共有排他を保証する。
	template<class Backend> bool matchesCommitted(Backend& b,const Payload& expected){ return loadSelected(b)==JournalLoadStatus::Valid && std::equal(expected.begin(),expected.end(),body_.begin()+8); }
	// 古い有効スロットは消さず、書き込みと読み戻しが成功した後だけコミットマーカーを書く。
	template<class Backend> bool save(Backend& b,const Payload& data){
		if(!beginSave(b,data)){ return false; }
		while(pending()){ advanceSave(b,[](){ return true; }); }
		return state_==JournalSaveStep::Saved;
	}
};
}

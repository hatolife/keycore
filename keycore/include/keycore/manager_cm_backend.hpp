#pragma once
#include <keycore/manager_cm_session.hpp>
namespace keycore {
// CTAP内部専用の借用情報。秘密鍵・公開鍵を含めず、コールバック外に識別子を保持しない。
struct ManagerCmRecord {
	ManagerPasskeyDisplay display{};
	const std::uint8_t* credential=nullptr;
	std::size_t credentialSize=0;
	const std::uint8_t* user=nullptr;
	std::size_t userSize=0;
	bool valid() const{ return display.valid() && credential && credentialSize && credentialSize<=4096 && user && userSize && userSize<=64; }
};
// ProviderはgrantのCM権限を各呼出しで検査する。全操作は同じCoordinatorの排他下で実行する。
// info(grant,info), withRecord(grant,index,visit), erase(grant,revision,index,verify) はboolを返す。
// withRecordは検証済みの借用行を同期で一度だけvisitへ渡す。eraseは世代と行を再取得し、verifyがtrueの場合だけ標準CMの個別削除を確定する。
// eraseは同じcredential IDが複数存在する場合を拒否し、他の行を変更しない。全標準CTAP変更をrevisionへ反映する。
// Clockは単調ms、DigestはManagerCmRecordのRP ID・credential ID・user handleを長さ付きで暗号学的に拘束する。
template<class Provider,class Clock,class Digest> class ManagerCmBackend {
	ManagerCmSession<Provider>& cm_;
	Provider& provider_;
	Clock& clock_;
	Digest& digest_;
	static void wipe(ManagerPasskeyRecord& r){ volatile unsigned char* p=reinterpret_cast<volatile unsigned char*>(&r); for(std::size_t i=0;i<sizeof(r);++i){ p[i]=0; } }
	struct Tag {
		std::uint8_t data[32]{};
		~Tag(){ volatile std::uint8_t* d=data; for(unsigned i=0;i<sizeof(data);++i){ d[i]=0; } }
	};
	std::uint64_t currentGrant(std::uint32_t session){ return cm_.usesProvider(provider_)?cm_.grantFor(session,clock_()):0; }
	// 論理インデックスは一時的。対象のIDを単独でも照合し、別RPの重複を含めて書込み前に拒否する。
	bool unique(std::uint32_t session,std::uint64_t grant,const ManagerPasskeyInfo& before,std::uint32_t index,Tag& selected,Tag& retained){
		typename Digest::Catalog catalog;
		for(std::uint32_t step=0;step<before.existing;++step){
			const auto i=step==0?index:(step<=index?step-1:step);
			bool seen=false,ok=false;
			const bool read=provider_.withRecord(grant,i,[&](const ManagerCmRecord& row){
				if(seen){ ok=false; return false; }
				seen=true; Tag tag;
				if(!digest_.credential(row,tag.data)){ return false; }
				if(!step){ std::memcpy(selected.data,tag.data,32); }
				ok=!step || (std::memcmp(selected.data,tag.data,32)!=0 && catalog.retain(row));
				return ok;
			});
			if(!read || !seen || !ok || !authorized(session,grant)){ return false; }
		}
		ManagerPasskeyInfo after{};
		return info(session,after) && after==before && authorized(session,grant) && catalog.finish(retained.data);
	}
	// 件数と不在だけでなく、削除しなかった全行が同じ順序・内容で残ったことを確認。
	// 読取れない、または変化した場合は結果不明。書込みを再実行しない。
	template<class Permit> bool preserved(std::uint32_t session,std::uint64_t grant,const ManagerPasskeyInfo& before,
		const Tag& selected,const Tag& expected,Permit permit){
		ManagerPasskeyInfo start{},end{};
		if(!permit() || !authorized(session,grant) || !info(session,start) || !before.existing ||
			start.revision<=before.revision || start.existing!=before.existing-1){ return false; }
		typename Digest::Catalog catalog;
		for(std::uint32_t i=0;i<start.existing;++i){
			bool seen=false,valid=false;
			const bool read=provider_.withRecord(grant,i,[&](const ManagerCmRecord& row){
				if(seen){ valid=false; return false; }
				seen=true; Tag tag;
				valid=digest_.credential(row,tag.data) && std::memcmp(selected.data,tag.data,32)!=0 && catalog.retain(row);
				return valid;
			});
			if(!read || !seen || !valid || !permit() || !authorized(session,grant)){ return false; }
		}
		Tag actual;
		return catalog.finish(actual.data) && std::memcmp(actual.data,expected.data,32)==0 &&
			info(session,end) && end==start && authorized(session,grant) && permit();
	}
	bool authorized(std::uint32_t session,std::uint64_t grant){ return cm_.usesProvider(provider_) && grant && cm_.grantFor(session,clock_())==grant; }
	bool readRecord(std::uint64_t grant,std::uint32_t index,ManagerPasskeyRecord& out){
		bool seen=false,valid=false;
		const bool ok=provider_.withRecord(grant,index,[&](const ManagerCmRecord& raw){
			if(seen){ valid=false; return false; }
			seen=true;
			valid=raw.valid() && digest_(raw,out.identity);
			if(valid){ out.display=raw.display; valid=out.valid(); }
			return valid;
		});
		return ok && seen && valid;
	}
public:
	ManagerCmBackend(ManagerCmSession<Provider>& cm,Provider& provider,Clock& clock,Digest& digest):cm_(cm),provider_(provider),clock_(clock),digest_(digest){}
	ManagerCmBackend(const ManagerCmBackend&)=delete;
	ManagerCmBackend& operator=(const ManagerCmBackend&)=delete;
	std::uint32_t now(std::uint32_t){ return clock_(); }
	bool info(std::uint32_t session,ManagerPasskeyInfo& out){
		out={}; const auto grant=currentGrant(session); ManagerPasskeyInfo candidate{};
		if(!grant || !provider_.info(grant,candidate) || !candidate.revision || candidate.existing>1024 || !authorized(session,grant)){ return false; }
		out=candidate; return true;
	}
	bool read(std::uint32_t session,std::uint32_t index,ManagerPasskeyRecord& out){
		wipe(out); const auto grant=currentGrant(session);
		if(!grant || !readRecord(grant,index,out) || !authorized(session,grant)){ wipe(out); return false; }
		return true;
	}
	bool contains(std::uint32_t session,const std::uint8_t* identity,bool& found){
		found=false; if(!identity){ return false; }
		const auto grant=currentGrant(session); ManagerPasskeyInfo before{},after{};
		if(!grant || !info(session,before)){ return false; }
		unsigned matches=0; ManagerPasskeyRecord row{};
		for(std::uint32_t i=0;i<before.existing;++i){
			if(!readRecord(grant,i,row) || !authorized(session,grant)){ wipe(row); return false; }
			if(std::memcmp(row.identity,identity,32)==0){ ++matches; }
			wipe(row);
			if(matches>1){ return false; }
		}
		if(!info(session,after) || !(before==after) || !authorized(session,grant)){ return false; }
		found=matches==1; return true;
	}
	// 台帳照合等の内部処理専用。借用行はコールバック外へ保持せず、失敗時の候補は呼出し側が破棄する。
	template<class Visit> bool withVerifiedRecord(std::uint32_t session,const ManagerPasskeyInfo& expected,std::uint32_t index,const ManagerPasskeyRecord& selected,Visit visit){
		const auto grant=currentGrant(session); ManagerPasskeyInfo before{},after{};
		if(!grant || !info(session,before) || !(before==expected) || index>=before.existing || !selected.valid()){ return false; }
		bool seen=false,valid=false;
		const bool ok=provider_.withRecord(grant,index,[&](const ManagerCmRecord& raw){
			if(seen){ valid=false; return false; }
			seen=true; ManagerPasskeyRecord candidate{};
			valid=raw.valid() && digest_(raw,candidate.identity);
			if(valid){ candidate.display=raw.display; valid=candidate==selected && cm_.stillAuthorized(session,grant,clock_()); }
			wipe(candidate);
			if(valid){ valid=visit(raw); }
			return valid;
		});
		return ok && seen && valid && info(session,after) && before==after && authorized(session,grant);
	}
	template<class Permit> bool erase(std::uint32_t session,std::uint64_t revision,std::uint32_t index,const std::uint8_t* identity,Permit permit){
		if(!identity || !revision){ return false; }
		const auto grant=currentGrant(session); ManagerPasskeyInfo before{};
		if(!grant || !info(session,before) || before.revision!=revision || index>=before.existing){ return false; }
		Tag selected,retained;
		if(!unique(session,grant,before,index,selected,retained)){ return false; }
		bool seen=false,approved=false;
		const bool ok=provider_.erase(grant,revision,index,[&](const ManagerCmRecord& raw){
			if(seen){ approved=false; return false; }
			seen=true; ManagerPasskeyRecord candidate{};
			Tag current;
			approved=digest_.credential(raw,current.data) && std::memcmp(current.data,selected.data,32)==0 && digest_(raw,candidate.identity) && std::memcmp(candidate.identity,identity,32)==0 && cm_.stillAuthorized(session,grant,clock_()) && permit();
			wipe(candidate); return approved;
		});
		return ok && seen && approved && preserved(session,grant,before,selected,retained,permit);
	}
};
}

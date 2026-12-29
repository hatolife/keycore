#pragma once
#include "device_keys.hpp"
#include "vault_directory.hpp"

namespace keycore { namespace rp2350 {
enum class VaultStatus { Ok, Denied, Missing, Invalid, Conflict, Full, Failed, Uncertain };
enum class VaultHistory { Discard, Retain };
namespace vault_directory {
// Backendの専用領域をSecure側で排他所有する。0〜1はLog、2〜3は暗号化した索引、残りは3面のデータ。
template<class Backend,class Anchor,class Rng> class LargeVault {
	using Key=SecretBuffer<32>;
	using Log=ManagerOwnerAnchoredLog<Manifest{}.size(),Page,Backend,DeviceKeys::LogAuth,Anchor>;
	using S=VaultStatus;
	enum class Edit { Put, Delete, Restore };
	struct Scratch {
		Block block;
		Image image;
		std::array<Item,Group> index;
		Item clear,replacement;
		Manifest prior{};
		Word generation=0;
		void clearSecrets(){
			for(auto& item:index){ item.clear(); }
			clear.clear(); replacement.clear(); prior={}; generation=0;
		}
		Byte* entry(unsigned group){ return index[group/PerIndex].data()+(group%PerIndex)*2*Entry; }
	} work_;
	Backend& backend_;
	Rng& rng_;
	const Id vault_;
	const AnchorScope scope_;
	DeviceKeys::LogAuth auth_;
	Log log_;
	VaultMbedTlsAead aead_;
	bool busy_=false,stopped_=false;
	static unsigned address(unsigned group,unsigned bank){ return 4+3*group+bank; }
	static unsigned directory(Word g){ return 2+(g&1); }
	VaultDataBinding binding(unsigned record,Word g) const{ return {vault_,record,g}; }
	static unsigned ordinal(unsigned group,unsigned i){ return group*Group+i+1; }
	static Word indexId(unsigned i){ return 0x80000001u+i; }
	struct Lease {
		LargeVault& self;
		explicit Lease(LargeVault& s):self(s){ self.busy_=true; }
		~Lease(){ self.work_.clearSecrets(); self.busy_=false; }
	};
	bool allowed() const{
		return !busy_ && !stopped_ && vault_!=Id{} && scope_.valid() && scope_.purpose==AnchorPurpose::Vault;
	}
	template<class Guard> S read(unsigned sector,Guard& guard){
		for(unsigned p=0;p<Sector;p+=Page){
			if(!guard()){ return S::Denied; }
			if(!backend_.read(sector,p,work_.block.bytes.data()+p,Page)){ return S::Failed; }
		}
		return S::Ok;
	}
	template<class Guard> S write(unsigned sector,Hash& digest,Guard& guard){
		if(!work_.block.hash(digest)){ return S::Failed; }
		if(!guard()){ return S::Denied; }
		if(!backend_.erase(sector)){ return S::Failed; }
		for(unsigned p=0;p<Sector;p+=Page){
			if(!guard()){ return S::Denied; }
			if(!backend_.program(sector,p,work_.block.bytes.data()+p,Page)){ return S::Failed; }
		}
		const auto result=read(sector,guard);
		if(result!=S::Ok){ return result; }
		return work_.block.matches(digest)?S::Ok:S::Failed;
	}
	bool decode(Item& out,unsigned i,const VaultDataBinding& b,const Key& dek){
		return vault_data_detail::openScratch(out,b,dek,work_.block.frame(i),Frame,aead_);
	}
	bool encode(const Item& item,unsigned i,const VaultDataBinding& b,const Key& dek){
		if(!sealVaultData(work_.image,b,dek,item,aead_,rng_)){ return false; }
		work_.block.set(i,work_.image);
		return true;
	}
	bool current(){
		bool equal=false;
		return log_.matches(&work_.prior,equal)==OwnerLogState::Ready && equal;
	}
	template<class Guard> S load(Word expected,const Key& dek,Guard& guard){
		if(!guard()){ return S::Denied; }
		auto& w=work_;
		const auto state=log_.load(w.prior);
		if(state!=OwnerLogState::Ready){ return state==OwnerLogState::Empty?S::Missing:S::Failed; }
		const Word g=get32(w.prior.data()+24);
		Hash hash;
		std::copy_n(w.prior.data()+28,hash.size(),hash.begin());
		if(!g || w.prior!=manifest(vault_,g,hash)){ return S::Failed; }
		if(expected && g!=expected){ return S::Conflict; }
		const auto result=read(directory(g),guard);
		if(result!=S::Ok){ return result; }
		if(!w.block.matches(hash)){ return S::Failed; }
		for(unsigned i=0;i<Group;++i){
			if(!decode(w.index[i],i,binding(indexId(i),g),dek) || !zero(w.index[i].data()+IndexBytes,Payload-IndexBytes)){ return S::Failed; }
		}
		for(unsigned group=0;group<Groups;++group){
			Pair refs;
			if(!refs.decode(w.entry(group),g)){ return S::Failed; }
		}
		w.generation=g;
		return guard()?S::Ok:S::Denied;
	}
	template<class Guard> S commit(const Key& dek,Guard& guard){
		auto& w=work_;
		if(w.generation==UINT32_MAX || !log_.hasCommitCapacity()){ return S::Full; }
		const Word g=w.generation+1;
		for(unsigned i=0;i<Group;++i){
			if(!guard()){ return S::Denied; }
			if(!encode(w.index[i],i,binding(indexId(i),g),dek)){ return S::Failed; }
		}
		Hash hash;
		const auto result=write(directory(g),hash,guard);
		if(result!=S::Ok){ return result; }
		const auto next=manifest(vault_,g,hash);
		switch(log_.append(w.generation?&w.prior:nullptr,next,[&](){ return guard(); })){
		case OwnerLogWrite::Saved: return S::Ok;
		case OwnerLogWrite::Denied: return S::Denied;
		case OwnerLogWrite::Conflict: return S::Conflict;
		case OwnerLogWrite::Full: return S::Full;
		case OwnerLogWrite::Uncertain: stopped_=true; return S::Uncertain;
		default: return S::Failed;
		}
	}
	template<class Guard> S fetch(unsigned group,const Ref& ref,Guard& guard){
		if(!ref.generation){ return S::Missing; }
		const auto result=read(address(group,ref.bank),guard);
		if(result!=S::Ok){ return result; }
		return work_.block.matches(ref.digest)?S::Ok:S::Failed;
	}
	bool openItem(Item& item,unsigned group,unsigned pos,const Ref& ref,const Key& dek){
		return decode(item,pos,binding(ordinal(group,pos),ref.generation),dek) && validItem(item);
	}
	template<class Guard> S edit(Edit method,Word expected,unsigned id,const Format::Records* fields,VaultHistory history,
			const Key& dek,Guard& guard){
		if(!allowed()){ return S::Denied; }
		Lease lease(*this);
		if(!expected || !id || id>Capacity || (history!=VaultHistory::Discard && history!=VaultHistory::Retain)){ return S::Invalid; }
		if(expected==UINT32_MAX){ return S::Full; }
		auto& w=work_;
		if(!guard()){ return S::Denied; }
		if(method==Edit::Put && (!fields || !complete(*fields) || !format().encodeDisjoint(w.replacement,*fields))){ return S::Invalid; }
		if(method==Edit::Delete && !empty(w.replacement)){ return S::Failed; }
		const auto loaded=load(expected,dek,guard);
		if(loaded!=S::Ok){ return loaded; }
		if(!log_.hasCommitCapacity()){ return S::Full; }
		const auto group=(id-1)/Group,pos=(id-1)%Group;
		Pair prior;
		if(!prior.decode(w.entry(group),expected)){ return S::Failed; }
		if(method==Edit::Restore){
			if(!prior.history.generation || prior.live.changed!=pos){ return S::Missing; }
			const auto previous=fetch(group,prior.history,guard);
			if(previous!=S::Ok){ return previous; }
			if(!openItem(w.replacement,group,pos,prior.history,dek)){ return S::Failed; }
		}
		if(prior.live.generation){
			const auto active=fetch(group,prior.live,guard);
			if(active!=S::Ok){ return active; }
		}else if(method!=Edit::Put){ return S::Missing; }
		Pair next;
		next.live={expected+1,prior.freeBank(),pos,{}};
		for(unsigned i=0;i<Group;++i){
			if(!guard()){ return S::Denied; }
			if(prior.live.generation){
				if(!openItem(w.clear,group,i,prior.live,dek)){ return S::Failed; }
			}else if(!empty(w.clear)){ return S::Failed; }
			if(i==pos){
				Format::Records existing;
				if(!format().decode(existing,w.clear)){ return S::Failed; }
				if(method!=Edit::Put && !complete(existing)){ return S::Missing; }
				if(history==VaultHistory::Retain && complete(existing)){ next.history=prior.live; }
			}
			if(!encode(i==pos?w.replacement:w.clear,i,binding(ordinal(group,i),next.live.generation),dek)){ return S::Failed; }
			w.clear.clear();
		}
		const auto saved=write(address(group,next.live.bank),next.live.digest,guard);
		if(saved!=S::Ok){ return saved; }
		next.encode(w.entry(group));
		return commit(dek,guard);
	}
public:
	static constexpr unsigned sectors(){ return 4+3*Groups; }
	static constexpr unsigned capacity(){ return Capacity; }
	// 一つの保管庫に固有のDEK、Vault用の独立アンカーと同一のscopeを使用する。
	LargeVault(Backend& backend,Anchor& anchor,Rng& rng,DeviceKeys& keys,const Id& vault,const AnchorScope& scope)
		:backend_(backend),rng_(rng),vault_(vault),scope_(scope),auth_(keys,scope),log_(backend,auth_,anchor){}
	LargeVault(const LargeVault&)=delete;
	LargeVault& operator=(const LargeVault&)=delete;
	template<class Guard> S initialize(const Key& dek,Guard& guard){
		if(!allowed()){ return S::Denied; }
		Lease lease(*this);
		if(!guard()){ return S::Denied; }
		const auto state=log_.load(work_.prior);
		if(state==OwnerLogState::Ready){ return S::Conflict; }
		if(state!=OwnerLogState::Empty){ return S::Failed; }
		// 未登録は独立アンカーだけが判定する。Flashの空き領域から推定しない。
		return commit(dek,guard);
	}
	// 配送中はDEKを保持せず、同じ認証済み確定記録がなお最新かを検査する。
	bool matchesGeneration(Word expected){
		if(!allowed() || !expected){ return false; }
		Lease lease(*this);
		Manifest record;
		if(log_.load(record)!=OwnerLogState::Ready){ return false; }
		Hash hash;
		std::copy_n(record.data()+28,hash.size(),hash.begin());
		return hash!=Hash{} && record==manifest(vault_,expected,hash);
	}
	template<class Guard> S version(Word& generation,const Key& dek,Guard& guard){
		if(!allowed()){ return S::Denied; }
		Lease lease(*this);
		const auto result=load(0,dek,guard);
		if(result!=S::Ok){ return result; }
		if(!current()){ return S::Failed; }
		if(!guard()){ return S::Denied; }
		generation=work_.generation;
		return S::Ok;
	}
	template<class Guard> S put(Word expected,unsigned id,const Format::Records& fields,VaultHistory history,const Key& dek,Guard& guard){
		return edit(Edit::Put,expected,id,&fields,history,dek,guard);
	}
	template<class Guard> S erase(Word expected,unsigned id,const Key& dek,Guard& guard){
		return edit(Edit::Delete,expected,id,nullptr,VaultHistory::Discard,dek,guard);
	}
	template<class Guard> S restore(Word expected,unsigned id,const Key& dek,Guard& guard){
		return edit(Edit::Restore,expected,id,nullptr,VaultHistory::Discard,dek,guard);
	}
	// 確定後に別の許可で非現用・非履歴だけを消去する。中断しても同じ世代なら再試行できる。
	template<class Guard> S purge(Word expected,unsigned id,const Key& dek,Guard& guard){
		if(!allowed()){ return S::Denied; }
		Lease lease(*this);
		if(!expected || !id || id>Capacity){ return S::Invalid; }
		const auto result=load(expected,dek,guard);
		if(result!=S::Ok){ return result; }
		const auto group=(id-1)/Group;
		Pair refs;
		if(!refs.decode(work_.entry(group),expected)){ return S::Failed; }
		if(!refs.live.generation){ return S::Missing; }
		const auto verified=fetch(group,refs.live,guard);
		if(verified!=S::Ok){ return verified; }
		for(unsigned bank=0;bank<3;++bank){
			if(bank==refs.live.bank || (refs.history.generation && bank==refs.history.bank)){ continue; }
			if(!current()){ return S::Failed; }
			if(!guard()){ return S::Denied; }
			const auto sector=address(group,bank);
			if(!backend_.erase(sector)){ return S::Failed; }
			const auto check=read(sector,guard);
			if(check!=S::Ok){ return check; }
			for(auto b:work_.block.bytes){ if(b!=255){ return S::Failed; } }
		}
		return S::Ok;
	}
	// Permitは接続・権限と期限を照合する。consumeは対象と世代に拘束した一回再認証を消費する。
	// 同期出力先だけに借用させ、コールバック終了時に平文を消去する。
	template<class Permit,class Output> S use(Word expected,unsigned id,const Key& dek,Permit& permit,Output&& output){
		if(!allowed()){ return S::Denied; }
		Lease lease(*this);
		if(!expected || !id || id>Capacity){ return S::Invalid; }
		if(!permit.bound(vault_,expected,id)){ return S::Denied; }
		const auto result=load(expected,dek,permit);
		if(result!=S::Ok){ return result; }
		const auto group=(id-1)/Group,pos=(id-1)%Group;
		Pair refs;
		if(!refs.decode(work_.entry(group),expected)){ return S::Failed; }
		const auto loaded=fetch(group,refs.live,permit);
		if(loaded!=S::Ok){ return loaded; }
		Format::Records fields;
		if(!openItem(work_.clear,group,pos,refs.live,dek) || !format().decode(fields,work_.clear)){ return S::Failed; }
		if(!complete(fields)){ return S::Missing; }
		if(!current()){ return S::Failed; }
		if(!permit() || !permit.consume(vault_,expected,id) || !permit()){ return S::Denied; }
		return output(fields[2].data,fields[2].size)?S::Ok:S::Failed;
	}
};
}
using vault_directory::LargeVault;
}}

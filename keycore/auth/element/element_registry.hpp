#pragma once
#include "es256_verify.hpp"
#include "../secret/independent_anchor.hpp"
#include "../secret/manager_vault_data.hpp"

namespace keycore {
// 0122。未確認の生成・削除を登録済みと区別する。実際のチップ容量は別途確認する。
enum class ElementState:std::uint8_t { Empty, Creating, Active, Deleting };
enum class ElementRecovery { Blocked, Absent, Orphaned, NeedsApproval };
template<class Backend,class Auth,class Channel> class ElementRegistry {
	template<class,class> friend class RegisteredElement;
	using Byte=std::uint8_t;
	using Anchor=IndependentAnchor<Channel>;
	static constexpr unsigned Count=8, Header=50, Stride=136;
	static constexpr unsigned Size=Header+Count*Stride;
	using Sealed=VaultDataImage<Size>;
	using Log=ManagerOwnerAnchoredLog<Sealed{}.bytes.size(),256,Backend,Auth,Anchor>;
	using Payload=SecretBuffer<Size>;
	struct Check {
		void* context;
		bool (*invoke)(void*);
		template<class Guard> explicit Check(Guard& guard):context(&guard),
			invoke([](void* p){ return (*static_cast<Guard*>(p))(); }){}
		bool operator()() const{ return invoke(context); }
	};
	static_assert(Log::recordBytes()<=4096,"registry sector");
	const ElementIdentity identity_;
	Anchor anchor_;
	Auth& auth_;
	Log log_;
	Sealed sealed_{},candidate_{};
	Payload image_{};
	bool fresh_=true,ready_=false,busy_=false;
	struct Lock {
		bool& flag;
		explicit Lock(bool& b):flag(b){ flag=true; }
		~Lock(){ flag=false; }
	};
	static void put(Byte* p,std::uint32_t n,unsigned bytes){
		for(unsigned i=0;i<bytes;++i){ p[i]=static_cast<Byte>(n>>(8*i)); }
	}
	static std::uint32_t get(const Byte* p,unsigned bytes){
		std::uint32_t value=0;
		for(unsigned i=0;i<bytes;++i){ value|=std::uint32_t(p[i])<<(8*i); }
		return value;
	}
	std::array<Byte,Header> header() const{
		std::array<Byte,Header> p{{'K','C','E','L',1,Count}};
		std::copy(identity_.chip.begin(),identity_.chip.end(),p.begin()+8);
		std::copy(identity_.board.begin(),identity_.board.end(),p.begin()+26);
		put(p.data()+42,identity_.principal,4);
		put(p.data()+46,identity_.epoch,4);
		return p;
	}
	static Byte* entry(Payload& p,unsigned index){ return p.data()+Header+index*Stride; }
	static const Byte* entry(const Payload& p,unsigned index){ return p.data()+Header+index*Stride; }
	static ElementState state(const Byte* p){ return static_cast<ElementState>(*p); }
	ElementHandle decode(const Byte* p) const{
		ElementHandle h{{identity_,ElementPurpose::FidoEs256,0x4b430000u|get(p+1,2),get(p+3,4)},{}};
		std::copy_n(p+7,32,h.key.rp.begin());
		std::copy_n(p+39,32,h.key.credential.begin());
		std::copy_n(p+71,65,h.point.begin());
		return h;
	}
	static void encode(Byte* p,ElementState mode,const ElementHandle& h){
		*p=static_cast<Byte>(mode);
		put(p+1,h.key.object,2); put(p+3,h.key.generation,4);
		std::copy(h.key.rp.begin(),h.key.rp.end(),p+7);
		std::copy(h.key.credential.begin(),h.key.credential.end(),p+39);
		std::copy(h.point.begin(),h.point.end(),p+71);
	}
	bool valid(const Payload& payload) const{
		const auto expected=header();
		if(!std::equal(expected.begin(),expected.begin()+6,payload.data()) ||
			!std::equal(expected.begin()+8,expected.begin()+Header,payload.data()+8)){ return false; }
		const auto last=get(payload.data()+6,2);
		for(unsigned i=0;i<Count;++i){
			const auto* p=entry(payload,i);
			if(state(p)==ElementState::Empty){
				if(!std::all_of(p,p+Stride,[](Byte b){ return b==0; })){ return false; }
				continue;
			}
			const auto h=decode(p);
			if(!h.key.valid() || !get(p+1,2) || get(p+1,2)>last){ return false; }
			if(state(p)==ElementState::Creating){
				if(h.point!=ElementPoint{}){ return false; }
			}else{
				ElementEs256Verifier verifier;
				if((state(p)!=ElementState::Active && state(p)!=ElementState::Deleting) || !verifier.load(h.point)){
					return false;
				}
			}
			for(unsigned j=0;j<i;++j){
				const auto* q=entry(payload,j);
				if(state(q)==ElementState::Empty){ continue; }
				const auto other=decode(q);
				if(other.key.object==h.key.object || other.key.credential==h.key.credential ||
					(h.point!=ElementPoint{} && h.point==other.point)){ return false; }
			}
		}
		return true;
	}
	bool current(){
		bool same=false;
		ready_=ready_ && log_.matches(&sealed_.bytes,same)==OwnerLogState::Ready && same;
		if(!ready_){ image_.clear(); }
		return ready_;
	}
	// 排他中の作業領域で変更し、失敗した場合はこのインスタンスからの再利用を許さない。
	bool save(Check guard,bool initial=false){
		ready_=false;
		if(!valid(image_) || !auth_.protect(candidate_,image_) ||
			log_.append(initial?nullptr:&sealed_.bytes,candidate_.bytes,guard)!=OwnerLogWrite::Saved){
			image_.clear();
			return false;
		}
		sealed_=candidate_; ready_=true;
		if(current() && guard()){ return true; }
		ready_=false; image_.clear();
		return false;
	}
	unsigned locate(const ElementHash& credential) const{
		for(unsigned i=0;i<Count;++i){
			const auto* p=entry(image_,i);
			if(state(p)!=ElementState::Empty && std::equal(credential.begin(),credential.end(),p+39)){ return i; }
		}
		return Count;
	}
	unsigned available() const{
		for(unsigned i=0;i<Count;++i){
			if(state(entry(image_,i))==ElementState::Empty){ return i; }
		}
		return Count;
	}
	bool exact(const ElementHandle& h,ElementState status) const{
		const auto i=locate(h.key.credential);
		if(i==Count){ return false; }
		const auto* p=entry(image_,i);
		return state(p)==status && decode(p)==h;
	}
	std::uint32_t nextId() const{
		const auto n=get(image_.data()+6,2);
		return n==0xffff?0:0x4b430001u+n;
	}
	template<class Guard> bool reserve(const ElementKey& key,Guard check){
		const auto i=available();
		if(!current() || i==Count || !(key.identity==identity_) || !key.valid() ||
			key.object!=nextId() || locate(key.credential)!=Count || !anchor_.hasCommitCapacity(2)){ return false; }
		put(image_.data()+6,key.object,2);
		encode(entry(image_,i),ElementState::Creating,{key,{}});
		return save(Check(check));
	}
	template<class Guard> bool change(const ElementHandle& previous,ElementState state,
			const ElementHandle& replacement,ElementState mode,Guard check){
		if(!current() || !exact(previous,state) ||
			!anchor_.hasCommitCapacity(mode==ElementState::Deleting?2:1)){ return false; }
		auto* p=entry(image_,locate(previous.key.credential));
		if(mode==ElementState::Empty){ std::fill_n(p,Stride,0); }
		else{ encode(p,mode,replacement); }
		return save(Check(check));
	}
public:
	// 1個体に一つの正本。認証主体の交代や旧個体の再利用で初期化を許可しない。
	static constexpr std::uint32_t Object=0x4b43454cu;
	static constexpr unsigned capacity(){ return Count; }
	ElementRegistry(Backend& flash,Auth& auth,Channel& channel,const AnchorScope& scope,
			const AnchorId& session,const ElementIdentity& identity)
		:identity_(identity),anchor_(channel,scope,session),auth_(auth),log_(flash,auth,anchor_){
		fresh_=identity.valid() && (identity.principal>>16)==0x4b41 && (identity.principal&0xffffu) &&
			scope.device==identity.board && scope.purpose==AnchorPurpose::Element && scope.object==Object && auth_.bound(scope);
	}
	ElementRegistry(const ElementRegistry&)=delete;
	ElementRegistry& operator=(const ElementRegistry&)=delete;
	// 製造登録専用。自動で空の台帳を作らない。
	template<class Guard> bool enroll(Guard check){
		if(!fresh_ || busy_){ return false; }
		Lock lock(busy_); fresh_=false;
		const auto h=header();
		std::copy(h.begin(),h.end(),image_.data());
		return log_.load(sealed_.bytes)==OwnerLogState::Empty && check() && save(Check(check),true);
	}
	bool open(){
		if(!fresh_ || busy_){ return false; }
		Lock lock(busy_); fresh_=false;
		ready_=log_.load(sealed_.bytes)==OwnerLogState::Ready && auth_.recover(image_,sealed_) && valid(image_);
		if(!ready_){ image_.clear(); }
		return ready_;
	}
	bool find(const ElementHash& credential,ElementHandle& handle){
		handle={};
		if(busy_){ return false; }
		Lock lock(busy_);
		if(!current()){ return false; }
		const unsigned i=locate(credential);
		if(i==Count || state(entry(image_,i))!=ElementState::Active){ return false; }
		handle=decode(entry(image_,i));
		return true;
	}
	bool nextObject(std::uint32_t& id){
		id=0;
		if(busy_){ return false; }
		Lock lock(busy_);
		if(!current() || available()==Count || !anchor_.hasCommitCapacity(2)){ return false; }
		id=nextId();
		return id!=0;
	}
	// 保護側の復旧処理でのみ使用する。不明な生成結果に公開点を付け足さない。
	bool pending(unsigned index,ElementState& mode,ElementHandle& handle){
		mode=ElementState::Empty; handle={};
		if(busy_ || index>=Count){ return false; }
		Lock lock(busy_);
		if(!current()){ return false; }
		const auto* p=entry(image_,index);
		if(state(p)!=ElementState::Creating && state(p)!=ElementState::Deleting){ return false; }
		mode=state(p); handle=decode(p);
		return true;
	}
};
}

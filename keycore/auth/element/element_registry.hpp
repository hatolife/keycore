#pragma once
#include "es256_verify.hpp"
#include "se050.hpp"
#include "../secret/independent_anchor.hpp"
#include "../secret/manager_vault_data.hpp"

namespace keycore {
// 0122。未確認の生成・削除を登録済みと区別する。実際のチップ容量は別途確認する。
enum class ElementState:std::uint8_t { Empty, Creating, Active, Deleting };
enum class ElementChange:std::uint8_t { Active, Proving, Retiring, Blocked };
enum class ElementStep { Prepare, Activate, Finish };
enum class ElementPlan { Blocked, Excluded, Available };
enum class ElementRecovery { Blocked, Absent, Orphaned, NeedsApproval };
template<class Backend,class Auth,class Channel> class ElementRegistry {
	template<class,class> friend class RegisteredElement;
	using Byte=std::uint8_t;
	using Anchor=IndependentAnchor<Channel>;
	using Registration=typename Auth::Registration;
	static constexpr unsigned Count=8, Header=280, Stride=136;
	static constexpr unsigned Primary=42, RegistrationSize=117, Phase=159, Alternate=160;
	static_assert(Primary+RegistrationSize==Phase && Alternate+RegistrationSize<=Header,"registration layout");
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
	ElementIdentity identity_;
	Anchor anchor_;
	Auth& auth_;
	Log log_;
	Sealed sealed_{},candidate_{};
	Payload image_{};
	bool fresh_=true,ready_=false,busy_=false;
	const Check* lease_=nullptr;
	bool live() const{ return !lease_ || (*lease_)(); }
	struct Lock {
		bool& flag;
		const bool previous;
		explicit Lock(bool& b):flag(b),previous(b){ flag=true; }
		~Lock(){ flag=previous; }
	};
	static void put(Byte* p,std::uint32_t n,unsigned bytes){
		for(unsigned i=0;i<bytes;++i){ p[i]=static_cast<Byte>(n>>(8*i)); }
	}
	static std::uint32_t get(const Byte* p,unsigned bytes){
		std::uint32_t value=0;
		for(unsigned i=0;i<bytes;++i){ value|=std::uint32_t(p[i])<<(8*i); }
		return value;
	}
	std::array<Byte,Primary> header() const{
		std::array<Byte,Primary> p{{'K','C','E','L',2,Count}};
		std::copy(identity_.chip.begin(),identity_.chip.end(),p.begin()+8);
		std::copy(identity_.board.begin(),identity_.board.end(),p.begin()+26);
		return p;
	}
	static void encodeRegistration(Byte* p,const Registration& r){
		static_assert(8+Registration{}.version.size()+Registration{}.image.bytes.size()==RegistrationSize,"SE050 record size");
		put(p,r.identity.principal,4); put(p+4,r.identity.epoch,4);
		std::copy(r.version.begin(),r.version.end(),p+8);
		std::copy(r.image.bytes.begin(),r.image.bytes.end(),p+15);
	}
	Registration registration(const Byte* p) const{
		Registration r;
		r.identity=identity_; r.identity.principal=get(p,4); r.identity.epoch=get(p+4,4);
		std::copy_n(p+8,r.version.size(),r.version.begin());
		std::copy_n(p+15,r.image.bytes.size(),r.image.bytes.begin());
		return r;
	}
	bool steady() const{ return ready_ && !image_.data()[Phase]; }
	static Byte* entry(Payload& p,unsigned index){ return p.data()+Header+index*Stride; }
	static const Byte* entry(const Payload& p,unsigned index){ return p.data()+Header+index*Stride; }
	// 0132。状態の最上位ビットを本人確認の必須指定に使う。旧形式の0〜3はそのまま読む。
	static constexpr Byte VerifiedOnly=0x80;
	static ElementState state(const Byte* p){ return static_cast<ElementState>(*p&0x7f); }
	ElementHandle decode(const Byte* p) const{
		ElementHandle h{{identity_,ElementPurpose::FidoEs256,0x4b430000u|get(p+1,2),get(p+3,4)},{}};
		h.key.requireUv=(*p&VerifiedOnly)!=0;
		std::copy_n(p+7,32,h.key.rp.begin());
		std::copy_n(p+39,32,h.key.credential.begin());
		std::copy_n(p+71,65,h.point.begin());
		return h;
	}
	static void encode(Byte* p,ElementState mode,const ElementHandle& h){
		*p=static_cast<Byte>(mode)|(h.key.requireUv?VerifiedOnly:0);
		put(p+1,h.key.object,2); put(p+3,h.key.generation,4);
		std::copy(h.key.rp.begin(),h.key.rp.end(),p+7);
		std::copy(h.key.credential.begin(),h.key.credential.end(),p+39);
		std::copy(h.point.begin(),h.point.end(),p+71);
	}
	static bool successor(const Registration& old,const Registration& next){
		const auto& a=old.identity;
		const auto& b=next.identity;
		return old.stored() && next.stored() && a.board==b.board && a.chip==b.chip && old.version==next.version &&
			(a.principal&0xffffu)!=0xffffu && b.principal==a.principal+1 && a.epoch!=UINT32_MAX && b.epoch==a.epoch+1;
	}
	static bool vacant(const Payload& p){
		return std::all_of(p.data()+Header,p.data()+Size,[](Byte b){ return !b; });
	}
	bool valid(const Payload& payload) const{
		const auto expected=header();
		if(!std::equal(expected.begin(),expected.begin()+6,payload.data()) ||
			!std::equal(expected.begin()+8,expected.end(),payload.data()+8)){ return false; }
		const auto active=registration(payload.data()+Primary);
		if(!(active.identity==identity_) || !active.stored()){ return false; }
		const auto mode=static_cast<ElementChange>(payload.data()[Phase]);
		const auto* end=payload.data()+Header;
		if(!std::all_of(payload.data()+Alternate+RegistrationSize,end,[](Byte b){ return !b; })){ return false; }
		if(mode!=ElementChange::Active){
			if(!vacant(payload)){ return false; }
			const auto other=registration(payload.data()+Alternate);
			return (mode==ElementChange::Proving && successor(active,other)) ||
				(mode==ElementChange::Retiring && successor(other,active));
		}
		if(!std::all_of(payload.data()+Alternate,end,[](Byte b){ return !b; })){ return false; }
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
		ready_=ready_ && live() && log_.matches(&sealed_.bytes,same)==OwnerLogState::Ready && same && live();
		if(!ready_){ image_.clear(); }
		return ready_;
	}
	// 排他中の作業領域で変更し、失敗した場合はこのインスタンスからの再利用を許さない。
	bool save(Check guard,bool initial=false){
		// 確定待ちの間も通信主体の失効を検査し、物理承認だけで更新しない。
		auto approved=[&](){ return live() && guard(); };
		ready_=false;
		if(!approved() || !valid(image_) || !auth_.protect(candidate_,image_) ||
			log_.append(initial?nullptr:&sealed_.bytes,candidate_.bytes,Check(approved))!=OwnerLogWrite::Saved){
			image_.clear();
			return false;
		}
		sealed_=candidate_; ready_=true;
		if(current() && approved()){ return true; }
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
		if(!steady() || !current() || i==Count || !(key.identity==identity_) || !key.valid() ||
			key.object!=nextId() || locate(key.credential)!=Count || !anchor_.hasCommitCapacity(2)){ return false; }
		put(image_.data()+6,key.object,2);
		encode(entry(image_,i),ElementState::Creating,{key,{}});
		return save(Check(check));
	}
	template<class Guard> bool change(const ElementHandle& previous,ElementState state,
			const ElementHandle& replacement,ElementState mode,Guard check){
		if(!steady() || !current() || !exact(previous,state) ||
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
	bool boundTo(const AnchorId& device,const AnchorId& key,std::uint32_t generation) const{
		return steady() && identity_.board==device && auth_.bound({device,key,generation,Object,AnchorPurpose::Element});
	}
	ElementRegistry(Backend& flash,Auth& auth,Channel& channel,const AnchorScope& scope,
			const AnchorId& session,const ElementIdentity& identity)
		:identity_(identity),anchor_(channel,scope,session),auth_(auth),log_(flash,auth,anchor_){
		fresh_=identity.valid() && (identity.principal>>16)==0x4b41 && (identity.principal&0xffffu) &&
			scope.device==identity.board && scope.purpose==AnchorPurpose::Element && scope.object==Object && auth_.bound(scope);
	}
	ElementRegistry(const ElementRegistry&)=delete;
	ElementRegistry& operator=(const ElementRegistry&)=delete;
	// 製造登録専用。自動で空の台帳を作らない。
	template<class Guard> bool enroll(const Registration& record,Guard check){
		if(!fresh_ || busy_){ return false; }
		Lock lock(busy_); fresh_=false;
		const auto approved=record;
		auto permitted=[&](){ return check(approved); };
		if(!(approved.identity==identity_) || !permitted() || !auth_.authentic(approved) ||
			log_.load(sealed_.bytes)!=OwnerLogState::Empty || !permitted()){ return false; }
		const auto h=header();
		std::copy(h.begin(),h.end(),image_.data());
		encodeRegistration(image_.data()+Primary,approved);
		return save(Check(permitted),true);
	}
	bool open(){
		if(!fresh_ || busy_){ return false; }
		Lock lock(busy_); fresh_=false;
		ready_=log_.load(sealed_.bytes)==OwnerLogState::Ready && auth_.recover(image_,sealed_) && valid(image_);
		if(!ready_){ image_.clear(); }
		return ready_;
	}
	// 準備中・旧主体の廃止待ちは通常の接続を認めない。状態問合せ自体も最新性を検査する。
	ElementChange phase(){
		if(busy_ || lease_){ return ElementChange::Blocked; }
		Lock lock(busy_);
		return current()?static_cast<ElementChange>(image_.data()[Phase]):ElementChange::Blocked;
	}
	// 新旧の通信主体、手順、現在の製造権限と独立した物理承認を、保護側の監視元で毎回照合する。
	// 認証主体を参照するオブジェクトは移行できない。空き枠だけの台帳で採番を維持して進める。
	template<class Guard> bool prepareReplacement(const Registration& proposal,Guard& guard){
		if(busy_ || lease_ || !steady()){ return false; }
		Lock lock(busy_);
		const auto next=proposal;
		if(!current() || !anchor_.hasCommitCapacity(3) || !vacant(image_)){ return false; }
		const auto old=registration(image_.data()+Primary);
		auto approved=[&](){ return guard(ElementStep::Prepare,old,next); };
		if(!successor(old,next) || !approved() || !auth_.distinct(old,next) || !current() ||
			!anchor_.hasCommitCapacity(3) || !approved()){ return false; }
		image_.data()[Phase]=static_cast<Byte>(ElementChange::Proving);
		encodeRegistration(image_.data()+Alternate,next);
		return save(Check(approved));
	}
	// 新主体での相互認証、版と個体の再確認を毎段階で要求する。通信鍵の投入・削除は行わない。
	// Finishでは監視元が廃止を別途確認する。存在照会だけでは読取り制限と実際の廃止を区別できない。
	template<class Port,class Guard,class Random>
	bool advance(ElementStep step,Port& bus,Guard& guard,Random& rng){
		if(busy_ || lease_ || !ready_ || (step!=ElementStep::Activate && step!=ElementStep::Finish)){ return false; }
		Lock lock(busy_);
		const bool activate=step==ElementStep::Activate;
		const auto required=activate?ElementChange::Proving:ElementChange::Retiring;
		const unsigned budget=activate?2:1;
		if(!current() || image_.data()[Phase]!=static_cast<Byte>(required) ||
			!anchor_.hasCommitCapacity(budget) || !vacant(image_)){ return false; }
		const auto old=registration(image_.data()+(activate?Primary:Alternate));
		const auto next=registration(image_.data()+(activate?Alternate:Primary));
		struct Permit {
			Guard& guard;
			const ElementStep step;
			const Registration& old;
			const Registration& next;
			bool stopped=false;
			bool operator()(){
				if(!stopped && !guard(step,old,next)){ stopped=true; }
				return !stopped;
			}
			bool current(const Registration& r){
				if(!(r==next)){ stopped=true; }
				return (*this)();
			}
		} approved{guard,step,old,next};
		auto verify=[&](auto& driver){
			Se050Capacity capacity;
			return driver.probe(capacity) && approved() && (activate || driver.absent(old.identity.principal));
		};
		if(!successor(old,next) || !approved() || !auth_.connect(bus,next,approved,rng,verify) ||
			!current() || !anchor_.hasCommitCapacity(budget) || !approved()){ return false; }
		if(activate){
			identity_=next.identity;
			encodeRegistration(image_.data()+Primary,next);
			encodeRegistration(image_.data()+Alternate,old);
			image_.data()[Phase]=static_cast<Byte>(ElementChange::Retiring);
		}else{
			std::fill(image_.data()+Phase,image_.data()+Header,0);
		}
		return save(Check(approved));
	}
	// 署名用の接続に外部の登録画像を渡さない。通信中は世代・失効の監視を継続する。
	// 監視元は独立した排他所有を保証し、権限喪失を再接続まで保持する。
	template<class Port,class Monitor,class Random,class Visit>
	bool evaluate(Port& bus,Monitor& monitor,Random& rng,Visit visit){
		if(busy_ || lease_ || !steady()){ return false; }
		{
			Lock lock(busy_);
			if(!current()){ return false; }
		}
		const auto active=registration(image_.data()+Primary);
		struct Gate {
			ElementRegistry& registry;
			Monitor& monitor;
			const Registration& active;
			bool stopped=false;
			bool operator()(){
				if(stopped){ return false; }
				Lock lock(registry.busy_);
				if(!monitor.current(active)){ stopped=true; }
				return !stopped;
			}
			bool current(const Registration& requested){
				if(!(requested==active) || !registry.steady() || !(*this)()){ stopped=true; }
				return !stopped;
			}
		} gate{*this,monitor,active};
		const Check session(gate);
		struct Close { ElementRegistry& reg; ~Close(){ reg.lease_=nullptr; } } close{*this};
		lease_=&session;
		if(!auth_.connect(bus,active,gate,rng,visit)){ return false; }
		Lock lock(busy_);
		return current() && gate.current(active);
	}
	bool find(const ElementHash& credential,ElementHandle& handle){
		handle={};
		if(busy_ || !steady()){ return false; }
		Lock lock(busy_);
		if(!current()){ return false; }
		const unsigned i=locate(credential);
		if(i==Count || state(entry(image_,i))!=ElementState::Active){ return false; }
		handle=decode(entry(image_,i));
		return true;
	}
	// 保護側が本人確認と新しい物理承認を得た後だけ呼ぶ。照合不能を除外なしと扱わない。
	ElementPlan plan(const ElementHash& rp,const ElementHash* excludes,std::size_t count,
			ElementIdentity& identity,std::uint32_t& object){
		identity={}; object=0;
		using Result=ElementPlan;
		if(busy_ || lease_ || !steady() || rp==ElementHash{} || count>4 || (count && !excludes)){ return Result::Blocked; }
		Lock lock(busy_);
		if(!current()){ return Result::Blocked; }
		bool denied=false;
		for(std::size_t i=0;i<count;++i){
			if(excludes[i]==ElementHash{}){ return Result::Blocked; }
			const auto index=locate(excludes[i]);
			if(index==Count){ continue; }
			const auto* p=entry(image_,index);
			if(decode(p).key.rp!=rp){ continue; }
			if(state(p)!=ElementState::Active){ return Result::Blocked; }
			denied=true;
		}
		if(denied){ return Result::Excluded; }
		if(available()==Count || !anchor_.hasCommitCapacity(2) || !nextId()){ return Result::Blocked; }
		identity=identity_; object=nextId();
		return Result::Available;
	}
	bool nextObject(std::uint32_t& id){
		id=0;
		if(busy_){ return false; }
		Lock lock(busy_);
		if(!steady() || !current() || available()==Count || !anchor_.hasCommitCapacity(2)){ return false; }
		id=nextId();
		return id!=0;
	}
	// 保護側の復旧処理でのみ使用する。不明な生成結果に公開点を付け足さない。
	bool pending(unsigned index,ElementState& mode,ElementHandle& handle){
		mode=ElementState::Empty; handle={};
		if(busy_ || !steady() || index>=Count){ return false; }
		Lock lock(busy_);
		if(!current()){ return false; }
		const auto* p=entry(image_,index);
		if(state(p)!=ElementState::Creating && state(p)!=ElementState::Deleting){ return false; }
		mode=state(p); handle=decode(p);
		return true;
	}
};
}

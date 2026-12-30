#pragma once
#include "device_keys.hpp"
#include "release_manifest.hpp"

namespace keycore { namespace rp2350 {
// 0093。保護された起動監視側の隔離試験。起動・更新先の選択やOTP変更を実行しない。
// 通常側の要求、現在のファームウェア、自己申告の版から以下の証拠を作らない。
enum class BootCheck { Commission, Prepare, Select, Confirm, Authorize };
struct BootProfile {
	AnchorScope scope{};
	AnchorId layout{};
	std::uint32_t board=0;
	Pico2Role role{};
	std::uint16_t bits=0;
	bool valid() const{
		return scope.valid() && scope.purpose==AnchorPurpose::Firmware && scope.object==0x4b43424a &&
			layout!=AnchorId{} && bits && !(bits%24) && bits<=4095/3*24 && firmwareTarget(board,role);
	}
};
struct BootReceipt {
	BankImage bank{};
	FirmwareDigest statement{};
	std::uint32_t issuer=0,sequence=0;
	std::uint8_t signer=0;
	bool valid(RollbackFloor floor) const{
		return bank.valid(floor) && statement!=FirmwareDigest{} && issuer && sequence &&
			signer && signer<16 && !(signer&(signer-1));
	}
};
inline bool operator==(const BootReceipt& a,const BootReceipt& b){
	return a.bank==b.bank && a.statement==b.statement && a.issuer==b.issuer &&
		a.sequence==b.sequence && a.signer==b.signer;
}
// 監視側が保護された実領域を読み、ROMの署名と版・行一覧、配布者の署名と失効を検証した結果。
// 読取り不能と、検証を済ませて無効と判明した場合を区別する。
struct BootInspection {
	enum class Result { Unavailable, Rejected, Verified };
	Result result{};
	std::uint32_t board=0;
	Pico2Role role{};
	AnchorId layout{};
	BankImage rom{};
	std::uint8_t romKey=0;
	VerifiedRelease release{};
	bool read(const BootProfile& profile,unsigned slot,RollbackFloor floor,BootReceipt& out) const{
		out={};
		if(result==Result::Rejected){ return true; }
		if(result!=Result::Verified || !profile.valid() || !floor.valid() ||
			floor.bits!=profile.bits || release.firmware.rollbackBits!=profile.bits ||
			board!=profile.board || role!=profile.role || layout!=profile.layout ||
			rom.slot!=slot || rom.hash!=release.firmware.image || rom.version!=release.firmware.version ||
			rom.rollback!=release.firmware.rollback || romKey!=release.firmware.keyMask){ return false; }
		BootReceipt candidate{rom,release.statement,release.generation,release.sequence,romKey};
		if(!candidate.valid(floor)){ return false; }
		out=candidate;
		return true;
	}
};
struct BootObservation {
	RollbackFloor floor{};
	std::array<BootInspection,2> slots{};
	BankImage running{};
	AnchorId launched{};
	Isolation::Result isolation=Isolation::Result::Boot;
	bool selfTest=false;
};
// 試行識別子は保護された起動経路が実際の遷移と結び付ける。識別子だけに認証効果はない。
struct BootSelection {
	BootAction action=BootAction::Stop;
	BankImage bank{};
	AnchorId trial{};
};

namespace boot_detail {
struct Entry {
	BootPhase phase=BootPhase::Stable;
	std::uint32_t issuer=0,sequence=0;
	AnchorId trial{};
	BootReceipt current{},next{};
	BootRecord record() const{ return {phase,current.bank,next.bank}; }
	bool valid(RollbackFloor floor) const{
		if(!current.valid(floor) || issuer<current.issuer || sequence<current.sequence){ return false; }
		if(phase==BootPhase::Stable){ return next==BootReceipt{} && trial==AnchorId{}; }
		if(phase!=BootPhase::Prepared && phase!=BootPhase::Trying && phase!=BootPhase::Confirming){ return false; }
		if((phase==BootPhase::Prepared)!=(trial==AnchorId{})){ return false; }
		return next.valid(floor) && next.bank.slot!=current.bank.slot && next.bank.hash!=current.bank.hash &&
			next.statement!=current.statement && next.bank.version>current.bank.version &&
			next.bank.rollback>current.bank.rollback && next.sequence>current.sequence &&
			issuer==next.issuer && sequence==next.sequence;
	}
	void accept(const BootReceipt& image){
		current=image; next={}; phase=BootPhase::Stable; trial={};
		// 旧版へ復旧しても、一度受理した配布者世代と最大通番は維持する。
	}
};
// 先頭56 Bと2件の80 B。Logのヘッダー8 B、専用MAC 32 Bを含めて1ページ。
class Format {
	using Byte=std::uint8_t;
	static void put(Byte* p,std::uint32_t value,unsigned n=4){
		for(unsigned i=0;i<n;++i){ p[i]=static_cast<Byte>(value>>(8*i)); }
	}
	static std::uint32_t get(const Byte* p,unsigned n=4){
		std::uint32_t v=0;
		for(unsigned i=0;i<n;++i){ v|=std::uint32_t(p[i])<<(8*i); }
		return v;
	}
	static void write(Byte* p,const BootReceipt& image){
		const auto& bank=image.bank;
		std::copy(bank.hash.begin(),bank.hash.end(),p);
		put(p+32,bank.version); put(p+36,bank.rollback,2);
		p[38]=bank.slot; p[39]=image.signer;
		std::copy(image.statement.begin(),image.statement.end(),p+40);
		put(p+72,image.issuer); put(p+76,image.sequence);
	}
	static void read(const Byte* p,BootReceipt& image){
		auto& bank=image.bank;
		std::copy_n(p,32,bank.hash.begin());
		bank.version=get(p+32); bank.rollback=static_cast<std::uint16_t>(get(p+36,2));
		bank.slot=p[38]; image.signer=p[39];
		std::copy_n(p+40,32,image.statement.begin());
		image.issuer=get(p+72); image.sequence=get(p+76);
	}
public:
	using Payload=std::array<Byte,216>;
	static Payload encode(const BootProfile& profile,const Entry& entry){
		Payload bytes{{'K','C','B','J',1,static_cast<Byte>(entry.phase),static_cast<Byte>(profile.role)}};
		auto* p=bytes.data();
		put(p+8,profile.board); put(p+12,profile.bits,2);
		put(p+16,entry.issuer); put(p+20,entry.sequence);
		std::copy(profile.layout.begin(),profile.layout.end(),p+24);
		std::copy(entry.trial.begin(),entry.trial.end(),p+40);
		write(p+56,entry.current); write(p+136,entry.next);
		return bytes;
	}
	static bool decode(const BootProfile& profile,const Payload& bytes,RollbackFloor floor,Entry& out){
		const auto* p=bytes.data();
		Entry entry;
		entry.phase=static_cast<BootPhase>(p[5]); entry.issuer=get(p+16); entry.sequence=get(p+20);
		std::copy_n(p+40,16,entry.trial.begin());
		read(p+56,entry.current); read(p+136,entry.next);
		if(!entry.valid(floor) || encode(profile,entry)!=bytes){ return false; }
		out=entry;
		return true;
	}
};
}

// 1回の判定専用。起動前に使用できる独立した認証元・アンカー・監視元が必要。
// Monitorは両領域の検証、登録と更新の個別承認、試行の実行元、失効、排他を保護側で管理する。
// 観測から判定結果の使用までを一体で扱い、失効時に同じ記録や試行を再使用しない。
template<class Backend,class Auth,class Channel,class Monitor> class FirmwareJournal {
	using Format=boot_detail::Format;
	using Payload=Format::Payload;
	using Anchor=IndependentAnchor<Channel>;
	using Log=ManagerOwnerAnchoredLog<Payload{}.size(),256,Backend,Auth,Anchor>;
	static_assert(Log::recordBytes()==256,"boot record page");
	const BootProfile profile_;
	const AnchorId session_;
	Auth& auth_;
	Monitor& monitor_;
	Anchor anchor_;
	Log log_;
	bool fresh_=true,live_=false;
	BootCheck check_{};
	BootObservation observed_{};
	std::array<BootReceipt,2> verified_{};
	boot_detail::Entry entry_{};
	Payload previous_{};
	bool valid(){
		live_=live_ && auth_.bound(profile_.scope) && monitor_.current(check_,profile_,observed_);
		return live_;
	}
	bool start(BootCheck check){
		if(!fresh_){ return false; }
		fresh_=false;
		check_=check;
		live_=profile_.valid() && session_!=AnchorId{} && auth_.bound(profile_.scope) &&
			monitor_.observe(check,profile_,observed_);
		const auto f=observed_.floor;
		if(!valid() || !f.valid() || f.bits!=profile_.bits || observed_.isolation!=Isolation::Result::Match){ return false; }
		for(unsigned i=0;i<2;++i){
			if(!observed_.slots[i].read(profile_,i,f,verified_[i])){ return false; }
		}
		const auto state=log_.load(previous_);
		if(!valid()){ return false; }
		if(check==BootCheck::Commission){ return state==OwnerLogState::Empty; }
		return state==OwnerLogState::Ready && Format::decode(profile_,previous_,f,entry_);
	}
	bool current(const Payload& bytes){
		bool match=false;
		return valid() && log_.matches(&bytes,match)==OwnerLogState::Ready && match && valid();
	}
	bool save(unsigned budget){
		if(!entry_.valid(observed_.floor) || !anchor_.hasCommitCapacity(budget) || !valid()){ return false; }
		const auto next=Format::encode(profile_,entry_);
		const auto* expected=check_==BootCheck::Commission?nullptr:&previous_;
		return log_.append(expected,next,[&](){ return valid(); })==OwnerLogWrite::Saved && current(next);
	}
	std::array<BankImage,2> checked() const{
		std::array<BankImage,2> result{};
		for(const auto& image:verified_){
			// ハッシュが同一でも署名元・目録・世代・通番が変われば同じ候補として扱わない。
			if(image.bank.valid(observed_.floor) && (image==entry_.current || image==entry_.next)){
				result[image.bank.slot]=image.bank;
			}
		}
		return result;
	}
	bool running() const{
		return observed_.selfTest && observed_.launched==AnchorId{} && entry_.phase==BootPhase::Stable &&
			entry_.current.bank==observed_.running &&
			FirmwareRecovery::boot(entry_.record(),observed_.floor,checked()).action==BootAction::Current;
	}
public:
	FirmwareJournal(Backend& medium,Auth& auth,Channel& channel,Monitor& monitor,
			const BootProfile& profile,const AnchorId& session)
		:profile_(profile),session_(session),auth_(auth),monitor_(monitor),
		anchor_(channel,profile.scope,session),log_(medium,auth,anchor_){}
	FirmwareJournal(const FirmwareJournal&)=delete;
	FirmwareJournal& operator=(const FirmwareJournal&)=delete;

	bool commission(){
		if(!start(BootCheck::Commission) || observed_.running.slot>1){ return false; }
		entry_.current=verified_[observed_.running.slot];
		entry_.issuer=entry_.current.issuer; entry_.sequence=entry_.current.sequence;
		return running() && save(1);
	}
	bool prepare(){
		if(!start(BootCheck::Prepare) || !running()){ return false; }
		const auto& candidate=verified_[1-entry_.current.bank.slot];
		if(candidate.issuer<entry_.issuer || candidate.sequence<=entry_.sequence){ return false; }
		entry_.phase=BootPhase::Prepared; entry_.next=candidate;
		entry_.issuer=candidate.issuer; entry_.sequence=candidate.sequence;
		return save(4);
	}
	BootSelection select(){
		if(!start(BootCheck::Select) || !(observed_.running==BankImage{}) ||
			observed_.launched!=AnchorId{} || observed_.selfTest){ return {}; }
		const auto plan=FirmwareRecovery::boot(entry_.record(),observed_.floor,checked());
		switch(plan.action){
		case BootAction::TryOnce:
			entry_.phase=BootPhase::Trying; entry_.trial=session_;
			if(!save(3)){ return {}; }
			return {plan.action,entry_.next.bank,entry_.trial};
		case BootAction::Current:
			if(entry_.phase!=BootPhase::Stable){
				entry_.accept(entry_.phase==BootPhase::Confirming?entry_.next:entry_.current);
				if(!(entry_.current.bank==plan.record.current) || !save(1)){ return {}; }
			}else if(!current(previous_)){ return {}; }
			return {plan.action,entry_.current.bank,{}};
		case BootAction::ResolveFloor:
			// 下限の変更処理は実装しない。確定途中ではどちらの実行先も渡さない。
			if(current(previous_)){ return {plan.action,{},{}}; }
			return {};
		default:return {};
		}
	}
	bool confirm(){
		if(!start(BootCheck::Confirm) || entry_.trial==AnchorId{} || entry_.trial!=observed_.launched){ return false; }
		BootRecord confirmed;
		if(!FirmwareRecovery::confirm(entry_.record(),observed_.floor,checked(),
			observed_.running,observed_.selfTest,confirmed)){ return false; }
		entry_.phase=confirmed.phase;
		return save(2);
	}
	// 下限を確認して確定済みの版を通常起動した場合だけ、個体鍵の起動条件を引き渡す。
	bool authorize(DeviceBoot& out){
		out={};
		if(!start(BootCheck::Authorize) || !running() || !current(previous_)){ return false; }
		DeviceBoot result{observed_.isolation,observed_.floor,entry_.record(),checked(),observed_.running,profile_.scope.device};
		if(!result.ready() || !valid()){ return false; }
		out=result;
		return true;
	}
};
} }

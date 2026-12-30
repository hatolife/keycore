#pragma once
#include "device_keys.hpp"
#include "../../auth/element/element_registry.hpp"
#include "se050_t1_element.hpp"
#include <mbedtls/constant_time.h>

namespace keycore { namespace rp2350 {
// 0122。通信認証用の16 B、チップIDの18 B、アプレット版の7 Bを一緒に保護する。
// 通信セッションに渡す登録画像は暗号化したElementRegistryからだけ選ぶ。
struct Se050Registration {
	ElementIdentity identity{};
	std::array<std::uint8_t,7> version{};
	VaultDataImage<41> image{};
	bool valid() const{
		return identity.valid() && (identity.principal>>16)==0x4b41 && (identity.principal&0xffffu) &&
			version[0]==3 && (version[4]&2);
	}
	VaultDataBinding binding() const{ return {identity.board,identity.principal,identity.epoch}; }
	bool stored() const{
		const auto expected=vault_data_detail::header(binding(),41);
		return valid() && std::equal(expected.begin(),expected.end(),image.bytes.begin()) &&
			vault_data_detail::nonzero(image.bytes.data()+expected.size(),vault_data_detail::NonceSize);
	}
};
inline bool operator==(const Se050Registration& a,const Se050Registration& b){
	return a.identity==b.identity && a.version==b.version && a.image.bytes==b.image.bytes;
}

// 暗号化とアンカー用MACの鍵を分け、RP・資格情報のハッシュもFlashには平文で保存しない。
template<class Rng> class DeviceKeys::ElementLog {
	template<class,class,class> friend class keycore::ElementRegistry;
	using Registration=Se050Registration;
	DeviceKeys& keys_;
	const AnchorScope scope_;
	Rng& rng_;
	bool bound(const AnchorScope& s) const{
		return scope_==s && s.valid() && s.purpose==AnchorPurpose::Element && keys_.state_==State::Ready &&
			s.device==keys_.identity_.device && s.key==keys_.identity_.key && s.generation==keys_.identity_.generation;
	}
	VaultDataBinding binding() const{ return {scope_.device,scope_.object,scope_.generation}; }
	// 製造登録・交代時には封印を確認する。平文はこの処理から返さない。
	bool verify(const Registration& r,SecretBuffer<41>& record){
		return r.stored() && bound(scope_) && r.identity.board==scope_.device &&
			keys_.open(record,r.binding(),r.image,Use::Se050) && vault_data_detail::nonzero(record.data(),16) &&
			std::equal(r.identity.chip.begin(),r.identity.chip.end(),record.data()+16) &&
			std::equal(r.version.begin(),r.version.end(),record.data()+34);
	}
	bool authentic(const Registration& r){
		SecretBuffer<41> record;
		return verify(r,record);
	}
	bool distinct(const Registration& old,const Registration& next){
		// 封印のnonceや世代だけを変更した同一鍵の再登録を拒否する。
		SecretBuffer<41> a,b;
		return verify(old,a) && verify(next,b) && mbedtls_ct_memcmp(a.data(),b.data(),16)!=0;
	}
	template<class Port,class Monitor,class Random,class Visit>
	bool connect(Se050T1Element<Port>& bus,const Registration& r,Monitor& monitor,Random& rng,Visit visit){
		if(!bound(scope_) || !r.stored()){ return false; }
		ElementLink<Monitor> connection(keys_,monitor,r);
		return connection.evaluate(bus,rng,visit);
	}
	template<std::size_t N> bool protect(VaultDataImage<N>& out,const SecretBuffer<N>& plain){
		if(!bound(scope_) || !keys_.begin()){ return false; }
		Key key;
		VaultMbedTlsAead aead;
		// outは確定前の作業領域。大きな候補の二重コピーを避ける。
		return keys_.end(derive(key,keys_.master_,Use::ElementTable,scope_.device,scope_.object,scope_.generation) &&
			sealVaultData(out,binding(),key,plain,aead,rng_));
	}
	template<std::size_t N> bool recover(SecretBuffer<N>& plain,const VaultDataImage<N>& sealed){
		plain.clear();
		if(!bound(scope_) || !keys_.begin()){ return false; }
		Key key;
		VaultMbedTlsAead aead;
		if(!keys_.end(derive(key,keys_.master_,Use::ElementTable,scope_.device,scope_.object,scope_.generation) &&
			vault_data_detail::openScratch(plain,binding(),key,sealed.bytes.data(),sealed.bytes.size(),aead))){
			plain.clear();
			return false;
		}
		return true;
	}
public:
	ElementLog(DeviceKeys& keys,const AnchorScope& scope,Rng& rng):keys_(keys),scope_(scope),rng_(rng){}
	bool mac(const Byte* data,std::size_t n,Byte* out){
		return bound(scope_) && keys_.mac(scope_,data,n,out);
	}
};

// Secure側の1接続専用。通信鍵を受け取れるのは認証セッションだけ。
// Controlは登録情報と鍵世代・失効、起動と分離の維持を毎回照合し、一度の失効も見逃さない。
template<class Control> class DeviceKeys::ElementLink {
	friend class keycore::Se050AesSession;
	DeviceKeys& keys_;
	Control& control_;
	const Se050Registration registered_;
	Se050Profile profile_{};
	SecretBuffer<8> challenge_;
	bool attempted_=false,live_=false,taken_=false;
	bool current(){
		return keys_.state_==State::Ready && keys_.identity_.device==registered_.identity.board &&
			control_.current(registered_) && keys_.state_==State::Ready;
	}
	bool active(const Se050Profile& p){
		return live_ && p.identity==registered_.identity && p.version==registered_.version &&
			p.session==profile_.session && current() && live_;
	}
	bool acquire(const Se050Profile& p,SecretBuffer<16>& key,SecretBuffer<8>& challenge){
		key.clear(); challenge.clear();
		if(taken_ || !active(p)){ return false; }
		taken_=true;
		SecretBuffer<41> record;
		if(!keys_.open(record,registered_.binding(),registered_.image,Use::Se050) ||
			!vault_data_detail::nonzero(record.data(),16) ||
			!std::equal(p.identity.chip.begin(),p.identity.chip.end(),record.data()+16) ||
			!std::equal(p.version.begin(),p.version.end(),record.data()+34) || !active(p)){ return false; }
		std::copy_n(record.data(),16,key.data());
		std::copy_n(challenge_.data(),8,challenge.data());
		challenge_.clear();
		return true;
	}
	struct Close {
		ElementLink& self;
		~Close(){ self.live_=false; self.challenge_.clear(); self.profile_={}; }
	};
	template<class> friend class DeviceKeys::ElementLog;
	ElementLink(DeviceKeys& keys,Control& control,const Se050Registration& registered)
		:keys_(keys),control_(control),registered_(registered){}
	ElementLink(const ElementLink&)=delete;
	ElementLink& operator=(const ElementLink&)=delete;

public:
	// 試験用の製造登録。実チップへの投入や台帳の確定は行わない。空の出力だけを受け取る。
	template<class Rng> static bool protect(DeviceKeys& keys,Se050Registration& out,const ElementIdentity& identity,
			const std::array<Byte,7>& version,const SecretBuffer<16>& secret,Rng&& rng){
		Se050Registration candidate{identity,version,{}};
		if(!(out==Se050Registration{}) || !candidate.valid() || keys.state_!=State::Ready ||
			keys.identity_.device!=identity.board || !vault_data_detail::nonzero(secret.data(),secret.size())){ return false; }
		SecretBuffer<41> record;
		std::copy_n(secret.data(),16,record.data());
		std::copy(identity.chip.begin(),identity.chip.end(),record.data()+16);
		std::copy(version.begin(),version.end(),record.data()+34);
		if(!keys.seal(candidate.image,candidate.binding(),record,Use::Se050,rng)){ return false; }
		out=candidate;
		return true;
	}

	// 24 Bの新しい暗号乱数をセッション識別子とホスト側チャレンジに分ける。
	template<class Port,class Rng,class Visit>
	bool evaluate(Se050T1Element<Port>& access,Rng&& rng,Visit visit){
		if(attempted_){ return false; }
		attempted_=true;
		Close close{*this};
		if(!registered_.valid() || !current()){ return false; }
		{
			SecretBuffer<24> fresh;
			if(!rng(fresh.data(),fresh.size()) || !vault_data_detail::nonzero(fresh.data(),16) ||
				!vault_data_detail::nonzero(fresh.data()+16,8)){ return false; }
			profile_.identity=registered_.identity; profile_.version=registered_.version;
			std::copy_n(fresh.data(),16,profile_.session.begin());
			std::copy_n(fresh.data()+16,8,challenge_.data());
		}
		live_=true;
		return active(profile_) && access.evaluate(profile_,*this,visit) && taken_ && active(profile_);
	}
};
} }

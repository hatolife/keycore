#pragma once
#include "manager_client_scope.hpp"
#include <algorithm>
#include <array>
#include <cstddef>
namespace keycore {
using ManagerClientFingerprint=std::array<std::uint8_t,32>;
// 保護ログに保存する固定長画像。識別子は再登録でも再利用しない。
template<std::size_t Slots> class ManagerClientRegistry {
	static_assert(Slots>0 && Slots<=16,"invalid client capacity");
	static constexpr std::size_t Header=8, Entry=48;
public:
	using Image=std::array<std::uint8_t,Header+Slots*Entry>;
	struct Record { ManagerClientScope scope{}; ManagerClientFingerprint fingerprint{}; };
private:
	static std::uint64_t get(const std::uint8_t* p,unsigned n){ std::uint64_t v=0; for(unsigned i=0;i<n;++i){ v|=std::uint64_t(p[i])<<(8*i); } return v; }
	static void put(std::uint8_t* p,std::uint64_t v,unsigned n){ for(unsigned i=0;i<n;++i){ p[i]=static_cast<std::uint8_t>(v>>(8*i)); } }
	static bool nonzero(const ManagerClientFingerprint& f){ return std::any_of(f.begin(),f.end(),[](std::uint8_t b){ return b!=0; }); }
	static const std::uint8_t* slot(const Image& image,std::size_t i){ return image.data()+Header+i*Entry; }
	static std::uint8_t* slot(Image& image,std::size_t i){ return image.data()+Header+i*Entry; }
	static Record read(const std::uint8_t* p){
		Record r; r.scope.client=r.scope.registration=static_cast<std::uint32_t>(get(p,4)); r.scope.record=get(p+4,8); r.scope.resource=static_cast<ManagerClientResource>(p[12]); std::copy_n(p+16,32,r.fingerprint.begin()); return r;
	}
public:
	static Image initial(){ Image image{}; image[0]='K'; image[1]='C'; image[2]='C'; image[3]=1; return image; }
	static bool valid(const Image& image){
		if(image[0]!='K' || image[1]!='C' || image[2]!='C' || image[3]!=1){ return false; }
		const auto high=get(image.data()+4,4);
		for(std::size_t i=0;i<Slots;++i){
			const auto* p=slot(image,i); const auto r=read(p);
			if(!r.scope.client){ if(!std::all_of(p,p+Entry,[](std::uint8_t b){ return b==0; })){ return false; } continue; }
			if(!r.scope.valid() || r.scope.client>high || p[13] || p[14] || p[15] || !nonzero(r.fingerprint)){ return false; }
			for(std::size_t j=0;j<i;++j){ const auto other=read(slot(image,j)); if(other.scope.client && (other.scope.client==r.scope.client || other.fingerprint==r.fingerprint)){ return false; } }
		}
		return true;
	}
	static bool find(const Image& image,const ManagerClientFingerprint& fingerprint,ManagerClientScope& scope){
		scope={}; if(!valid(image) || !nonzero(fingerprint)){ return false; }
		for(std::size_t i=0;i<Slots;++i){ const auto r=read(slot(image,i)); if(r.scope.client && r.fingerprint==fingerprint){ scope=r.scope; return true; } }
		return false;
	}
	// 更新候補だけを生成する。永続確定と所有者の対象限定再認証は呼出し元の責務とする。
	static bool add(const Image& before,const ManagerClientFingerprint& fingerprint,ManagerClientResource resource,std::uint64_t record,Image& after){
		if(!valid(before) || !nonzero(fingerprint) || get(before.data()+4,4)==UINT32_MAX){ return false; }
		const auto id=static_cast<std::uint32_t>(get(before.data()+4,4)+1); const ManagerClientScope scope{id,record,id,resource}; if(!scope.valid()){ return false; }
		std::size_t free=Slots;
		for(std::size_t i=0;i<Slots;++i){ const auto r=read(slot(before,i)); if(r.scope.client && r.fingerprint==fingerprint){ return false; } if(!r.scope.client && free==Slots){ free=i; } }
		if(free==Slots){ return false; }
		after=before; put(after.data()+4,id,4); auto* p=slot(after,free); put(p,id,4); put(p+4,record,8); p[12]=static_cast<std::uint8_t>(resource); std::copy(fingerprint.begin(),fingerprint.end(),p+16); return true;
	}
	static bool revoke(const Image& before,std::uint64_t client,Image& after){
		if(!valid(before) || !client){ return false; }
		for(std::size_t i=0;i<Slots;++i){ if(read(slot(before,i)).scope.client==client){ after=before; auto* p=slot(after,i); std::fill(p,p+Entry,0); return true; } }
		return false;
	}
};
// Loadは真正な最新の登録画像を取得する。通信層は証明書検証済みの接続番号とfingerprintだけを渡す。
// 単一実行文脈で使用し、接続番号は単調発行する。秘密データ取得・解除鍵・応答寿命は別の境界とする。
template<std::size_t Slots> class ManagerClientSession {
	using Registry=ManagerClientRegistry<Slots>;
	ManagerClientFingerprint fingerprint_{};
	ManagerClientScope scope_{};
	std::uint64_t channel_=0,lastChannel_=0,sequence_=0,pending_=0;
	std::uint32_t access_=0;
public:
	ManagerClientSession()=default;
	ManagerClientSession(const ManagerClientSession&)=delete;
	ManagerClientSession& operator=(const ManagerClientSession&)=delete;
	void close(){ fingerprint_={}; scope_={}; channel_=sequence_=pending_=0; access_=0; }
	template<class Load> bool begin(const ManagerClientFingerprint& fingerprint,std::uint64_t channel,std::uint32_t access,Load load){
		if(channel_ || !channel || channel<=lastChannel_ || !access){ return false; }
		lastChannel_=channel; typename Registry::Image image{}; ManagerClientScope candidate;
		if(!load(image) || !Registry::find(image,fingerprint,candidate)){ return false; }
		fingerprint_=fingerprint; scope_=candidate; channel_=channel; access_=access; return true;
	}
	// 配送直前にも呼び、失効・対象変更・保護ログ異常があれば接続全体を閉じる。
	template<class Load> bool live(std::uint64_t channel,std::uint32_t access,Load load){
		if(!channel_ || channel!=channel_ || access!=access_){ close(); return false; }
		typename Registry::Image image{}; ManagerClientScope current;
		if(!load(image) || !Registry::find(image,fingerprint_,current) || !managerClientScopeAllows(current,{scope_,channel_,access_},channel,access)){ close(); return false; }
		return true;
	}
	// 要求番号は接続内で一度限り。再送や対象違いは秘密取得を開始しない。
	template<class Load> bool admit(std::uint64_t channel,std::uint32_t access,std::uint64_t sequence,ManagerClientResource resource,std::uint64_t record,Load load){
		if(!live(channel,access,load) || pending_ || !sequence || sequence<=sequence_){ return false; }
		sequence_=sequence;
		if(scope_.resource!=resource || scope_.record!=record){ return false; }
		pending_=sequence; return true;
	}
	// 同じ許可済み要求に限り、配送前の生存を再検査する。解除リースも外側で毎回検査する。
	template<class Load> bool permit(std::uint64_t channel,std::uint32_t access,std::uint64_t sequence,Load load){ return live(channel,access,load) && sequence && sequence==pending_; }
	// 成功・失敗を問わず同じ要求番号の許可を一度だけ消費する。
	bool finish(std::uint64_t sequence){ if(!sequence || sequence!=pending_){ return false; } pending_=0; return true; }
};
}

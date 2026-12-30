#pragma once
#include "../physical_presence.hpp"
#include <mbedtls/sha256.h>
#include <algorithm>
#include <array>
#include <cstdint>

namespace keycore {
using ElementHash=std::array<std::uint8_t,32>;
using ElementPoint=std::array<std::uint8_t,65>;
struct ElementIdentity {
	std::array<std::uint8_t,18> chip{};
	std::array<std::uint8_t,16> board{};
	std::uint32_t principal=0, epoch=0;
	bool valid() const{ return chip!=decltype(chip){} && board!=decltype(board){} && principal && epoch; }
};
inline bool operator==(const ElementIdentity& a,const ElementIdentity& b){
	return a.chip==b.chip && a.board==b.board && a.principal==b.principal && a.epoch==b.epoch;
}
enum class ElementPurpose:std::uint8_t { FidoEs256=1 };
struct ElementKey {
	ElementIdentity identity{};
	ElementPurpose purpose{};
	std::uint32_t object=0, generation=0;
	ElementHash rp{}, credential{};
	bool requireUv=false;
	bool valid() const{
		return identity.valid() && purpose==ElementPurpose::FidoEs256 && object && object!=identity.principal &&
			generation && rp!=ElementHash{} && credential!=ElementHash{};
	}
};
inline bool operator==(const ElementKey& a,const ElementKey& b){
	return a.identity==b.identity && a.purpose==b.purpose && a.object==b.object &&
		a.generation==b.generation && a.rp==b.rp && a.credential==b.credential && a.requireUv==b.requireUv;
}
struct ElementHandle {
	ElementKey key{};
	ElementPoint point{};
};
inline bool operator==(const ElementHandle& a,const ElementHandle& b){ return a.key==b.key && a.point==b.point; }
struct ElementSignature {
	std::array<std::uint8_t,72> der{};
	std::size_t size=0;
};
enum class ElementOperation:std::uint8_t { Generate=1, Assert, Delete };
struct ElementRequest {
	ElementOperation operation{};
	ElementHandle handle{};
	ElementHash digest{};
	bool userVerified=false;
	std::uint32_t usbGeneration=0;
};
struct ElementOutput {
	ElementHandle created{};
	ElementSignature signature{};
};
enum class ElementResult { Denied, Waiting, Created, Signed, Deleted, Fault };
struct ElementInput {
	std::uint32_t now=0, usbGeneration=0;
	std::uint64_t keys=0;
	bool trusted=false, settings=false;
};

// 0122。保護された文脈が1件の要求、物理操作、専用チップを排他所有する。
// Authorityは信頼済みの登録状態、対象・用途・世代、UVと要求内容を独立に照合する。
template<class Driver,class Authority> class FidoElement {
	Driver& driver_;
	Authority& authority_;
	const PresencePolicy gesture_;
	const std::uint64_t localKeys_;
	PhysicalPresence presence_;
	ElementRequest request_{};
	std::uint32_t start_=0, timeout_=0;
	enum class State { Idle, Waiting, Busy, Stopped };
	State state_=State::Idle;
	bool cancelled_=false;

	ElementResult finish(ElementResult result){
		presence_.cancel(); request_={};
		state_=result==ElementResult::Fault?State::Stopped:State::Idle;
		return result;
	}
	bool permitted(const ElementInput& sample){
		return sample.trusted && !sample.settings && sample.usbGeneration==request_.usbGeneration &&
			sample.now-start_<timeout_ && authority_.allows(request_) && !cancelled_;
	}
	// 前後の台帳検査は再確認だけを行う。チップへの実行許可は共有する一回分に限る。
	struct Permission {
		FidoElement& owner;
		bool& checked;
		bool& granted;
		bool valid() const{ return owner.permitted(owner.authority_.input()); }
		bool operator()() const{
			if(checked){ granted=false; return false; }
			checked=true; granted=valid(); return granted;
		}
	};
	bool begin(ElementRequest request,std::uint32_t timeout){
		if(state_!=State::Idle || !request.handle.key.valid() || !timeout || timeout>=0x80000000u){ return false; }
		state_=State::Busy; cancelled_=false;
		const auto sample=authority_.input();
		start_=sample.now; timeout_=timeout;
		request.usbGeneration=sample.usbGeneration; request_=request;
		if(!request.usbGeneration || !permitted(sample) ||
			!presence_.begin(gesture_,localKeys_,false,false,start_,timeout_,request.usbGeneration,sample.settings)){
			finish(ElementResult::Denied); return false;
		}
		state_=State::Waiting;
		return true;
	}
public:
	FidoElement(Driver& driver,Authority& authority,PresencePolicy gesture,std::uint64_t localKeys)
		:driver_(driver),authority_(authority),gesture_(gesture),localKeys_(localKeys){}
	FidoElement(const FidoElement&)=delete;
	FidoElement& operator=(const FidoElement&)=delete;
	bool beginGenerate(const ElementKey& key,std::uint32_t timeout){
		return begin({ElementOperation::Generate,{key,{}}},timeout);
	}
	// 評価対象は拡張なしの37 Bの認証器データ。任意のダイジェストを署名するAPIは公開しない。
	bool beginAssertion(const ElementHandle& handle,const std::array<std::uint8_t,37>& data,
			const ElementHash& clientDataHash,std::uint32_t timeout){
		if(state_!=State::Idle || handle.point[0]!=4 || !std::equal(handle.key.rp.begin(),handle.key.rp.end(),data.begin()) ||
			(data[32]!=5 && (data[32]!=1 || handle.key.requireUv))){ return false; }
		ElementRequest req{ElementOperation::Assert,handle};
		req.userVerified=data[32]==5;
		std::array<std::uint8_t,69> message{};
		std::copy(data.begin(),data.end(),message.begin());
		std::copy(clientDataHash.begin(),clientDataHash.end(),message.begin()+data.size());
		return mbedtls_sha256(message.data(),message.size(),req.digest.data(),0)==0 && begin(req,timeout);
	}
	bool beginDelete(const ElementHandle& handle,std::uint32_t timeout){
		return handle.point[0]==4 && begin({ElementOperation::Delete,handle},timeout);
	}
	bool stopped() const{ return state_==State::Stopped; }
	void cancel(){
		if(state_==State::Busy){ cancelled_=true; }
		if(state_==State::Waiting){ finish(ElementResult::Denied); }
	}
	ElementResult poll(ElementOutput& out){
		using R=ElementResult;
		out={};
		if(state_==State::Stopped){ return R::Fault; }
		if(state_!=State::Waiting){ return R::Denied; }
		state_=State::Busy;
		const auto sample=authority_.input();
		if(!permitted(sample)){ return finish(R::Denied); }
		presence_.sample(sample.keys,false,false,sample.now,sample.usbGeneration,sample.trusted,sample.settings);
		if(presence_.event()==PresenceEvent::Waiting){ state_=State::Waiting; return R::Waiting; }
		if(!presence_.take(sample.now,sample.usbGeneration,sample.settings)){ return finish(R::Denied); }
		bool checked=false, granted=false;
		const Permission guard{*this,checked,granted};
		ElementOutput result{};
		R success=R::Fault;
		// 要求は承認開始時のコピーを使う。通信結果不明時や実行中の失効時は再送・出力を禁止する。
		switch(request_.operation){
		case ElementOperation::Generate:
			result.created.key=request_.handle.key;
			if(driver_.generate(request_.handle.key,guard,result.created.point)){ success=R::Created; }
			break;
		case ElementOperation::Assert:{
			// 署名回数の確定と最終確認を権限側に要求する。実行は同じ物理承認で1回に限る。
			bool invoked=false,signedOnce=false;
			auto sign=[&](){
				if(invoked){ signedOnce=false; return false; }
				invoked=true;
				signedOnce=driver_.sign(request_.handle,request_.digest,guard,result.signature);
				return signedOnce;
			};
			if(authority_.assertion(request_,[&](){ return guard.valid(); },sign) && signedOnce){ success=R::Signed; }
			break;
		}
		case ElementOperation::Delete:
			if(driver_.erase(request_.handle,guard)){ success=R::Deleted; }
			break;
		}
		if(success==R::Fault || !granted || !permitted(authority_.input())){ return finish(R::Fault); }
		out=result;
		return finish(success);
	}
};
}

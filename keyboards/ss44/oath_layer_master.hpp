#pragma once
#include "board.hpp"
#include "local_physical.hpp"
#include <keycore/split_release_state.hpp>
namespace ss44 {
// OathUsbRuntime に明示的に渡す専用レイヤー用の走査ポート。通常 Master の直接割当とは別の構成。
// 選択はローカルの2キー同時押し又は主キーの二度押し。論理Actionやマクロは受け取らない。
// どちらの選択も認証・承認には使わず、全解放後の別の新規押下だけを既存サービスに渡す。
template<class Master,class Port> class OathLayerMaster {
	enum class Phase { Reset, Idle, First, WaitTap, Second, Chord, Selected, Target };
	Master& master_;
	Port& port_;
	const unsigned layer_;
	const std::uint32_t primary_,secondary_;
	std::uint32_t targets_=0,since_=0,last_=0,first_=0,target_=0;
	Phase phase_=Phase::Reset;
	static bool single(std::uint32_t value){ return value && !(value&(value-1)); }
	std::uint32_t selectors() const{ return primary_|secondary_; }
	bool valid(std::uint32_t targets) const{
		const auto reserved=port_.reservedKeys()|ConfigApprovalKeys|ConfigEntryKeys;
		return layer_ && layer_<Layers && master_.oathLayer()==0 && targets && single(primary_) && single(secondary_) &&
			primary_!=secondary_ && !(selectors()&targets) && !((targets|selectors())&(reserved|~ConfigAllowedKeys));
	}
	bool discard(){ phase_=Phase::Reset; first_=target_=0; return false; }
public:
	OathLayerMaster(Master& master,Port& port,unsigned layer,std::uint32_t primary,std::uint32_t secondary):
		master_(master),port_(port),layer_(layer),primary_(primary),secondary_(secondary){}
	OathLayerMaster(const OathLayerMaster&)=delete;
	OathLayerMaster& operator=(const OathLayerMaster&)=delete;
	unsigned oathLayer() const{ return master_.oathLayer()==0?layer_:Layers; }
	bool oathLogicalIdle() const{ return master_.oathLogicalIdle(); }
	bool inputsReleased(std::uint32_t now,bool remote) const{ return master_.inputsReleased(now,remote); }
	bool requestOathCapture(std::uint32_t mask){
		if(!valid(mask)){ targets_=0; discard(); master_.requestOathCapture(0); return false; }
		if(mask!=targets_){ discard(); targets_=mask; }
		if(!master_.requestOathCapture(mask|selectors())){ return discard(); }
		return true;
	}
	bool oathCaptureActive(std::uint32_t mask) const{
		return mask==targets_ && valid(mask) && master_.oathCaptureActive(mask|selectors());
	}
	bool takeOathPhysical(std::uint32_t now,LocalPhysicalSample& out){
		out={}; LocalPhysicalSample sample;
		if(!oathCaptureActive(targets_) || !master_.takeOathPhysical(now,sample) || sample.now!=now ||
			port_.remote()!=keycore::SplitReleaseState::Released){ return discard(); }
		const auto bits=sample.raw|sample.stable;
		if(now-last_>5u || (bits&~(targets_|selectors()))){ discard(); }
		last_=now;
		const auto released=!bits && master_.inputsReleased(now,true);
		if(phase_==Phase::Reset){
			if(released){ phase_=Phase::Idle; }
			return false;
		}
		const auto elapsed=now-since_;
		if(phase_==Phase::Selected || phase_==Phase::Target){
			if(elapsed>=3000 || (bits && (!single(bits) || !(bits&targets_) || (target_ && bits!=target_)))){ return discard(); }
			if(bits){ phase_=Phase::Target; target_=bits; }
			// 1回の選択で1回しか試行できない。拒否時も次の選択を要求する。
			if(phase_==Phase::Target && released){ discard(); }
			out=sample; return true;
		}
		if((bits&targets_) || (phase_!=Phase::Idle && elapsed>=250)){ return discard(); }
		if(phase_==Phase::Idle){
			if(!sample.stable){ return false; }
			first_=sample.stable; since_=now; phase_=Phase::First;
		}
		if(phase_==Phase::First){
			if(sample.stable==selectors()){
				if(now-since_>70){ return discard(); }
				phase_=Phase::Chord;
			}else if(bits && (bits&~first_) && (!(bits&first_) || now-since_>70)){ return discard(); }
			else if(released){
				if(first_!=primary_){ return discard(); }
				phase_=Phase::WaitTap; since_=now;
			}
			return false;
		}
		if(phase_!=Phase::Chord && (bits&~primary_)){ return discard(); }
		if(phase_==Phase::WaitTap){
			if(sample.stable==primary_){ phase_=Phase::Second; since_=now; }
			return false;
		}
		if(released){ phase_=Phase::Selected; since_=now; }
		return false;
	}
};
}

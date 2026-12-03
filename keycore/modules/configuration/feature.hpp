#pragma once
#include <configuration.hpp>
namespace keycore {
// 設定用スイッチの新規押下を確認する。接続や起動をまたいだ許可は保持しない。
class SettingGate {
	bool sampled_=false, candidate_=false, armed_=false, allowed_=false;
	std::uint32_t changed_=0;
public:
	void reset(){ *this=SettingGate{}; }
	void sample(bool pressed,std::uint32_t now){
		if(!sampled_ || candidate_!=pressed){ sampled_=true; candidate_=pressed; changed_=now; allowed_=false; }
		if(now-changed_<20u){ return; }
		if(!pressed){ armed_=true; }else if(armed_){ allowed_=true; }
	}
	bool allowed(bool rawPressed) const{ return rawPressed && allowed_; }
};
class ConfigFeature {
	Configuration& config_;
	ConfigPacket response_{};
	bool pending_=false;
public:
	explicit ConfigFeature(Configuration& config):config_(config){}
	void reset(){ pending_=false; response_={}; }
	bool set(const std::uint8_t* data,std::size_t size,bool writeAllowed,bool idle){
		reset();
		if(!data || size!=response_.size()){ return false; }
		ConfigPacket request{}; for(std::size_t i=0;i<size;++i){ request[i]=data[i]; }
		response_=config_.process(request,writeAllowed,idle); pending_=true; return true;
	}
	std::size_t get(std::uint8_t* data,std::size_t size){
		if(!pending_ || !data || size<response_.size()){ return 0; }
		for(std::size_t i=0;i<response_.size();++i){ data[i]=response_[i]; }
		pending_=false; return response_.size();
	}
};
}

#pragma once
#if !defined(KEYCORE_FG16_HISTORY_EVALUATION) || !KEYCORE_FG16_HISTORY_EVALUATION || defined(KEYCORE_FG16_RAM_EVALUATION) || defined(PICO_RP2350)
#error Simulated FG16 history evaluation only
#endif
#include "ram_keyboard.hpp"
#include "settings_access.hpp"
#include "settings_device.hpp"
#include "settings_store.hpp"
#include <deferred_save.hpp>

namespace sss44 {
// 0128の評価用。設定HIDを処理するタスクと、予約済みの一段階を実行するタスクを直列化する。
template<class Port,class Device> class SettingsKeyboard {
	using Word=std::uint32_t;
	using Byte=std::uint8_t;
	using Packet=keycore::ConfigPacket;
	using Epoch=keycore::UsbControlEpoch;
	using State=keycore::SaveState;
	using Observation=SettingsObservation;
	using Driver=SettingsDevice<Device,SettingsKeyboard>;
	using Store=SettingsStore<Driver>;
	using Result=typename Store::Result;
	using Request=typename Store::Request;
	friend Driver;
	Device& device_;
	RamKeyboard<Port> input_;
	SettingsAccess access_;
	SettingsControl control_;
	Driver driver_;
	Store store_;
	Packet response_{};
	Request request_{};
	State state_=State::Idle;
	Word generation_=0,token_=0,since_=0,commandStarted_=0;
	std::array<Byte,48> command_{};
	std::size_t received_=0;
	bool receiving_=false,responsePending_=false,prepared_=false,executing_=false,invalidated_=false;
	bool online_=false,halted_=true,started_=false;
	static bool zeros(const Packet& p,std::size_t first){
		return std::all_of(p.begin()+first,p.end(),[](Byte v){ return v==0; });
	}
	static State outcome(Result result){
		switch(result){
		case Result::Pending: return State::Pending;
		case Result::Saved: return State::Saved;
		case Result::Unchanged: return State::Unchanged;
		case Result::Denied: case Result::Aborted: return State::Denied;
		case Result::Conflict: return State::Conflict;
		case Result::Invalid: return State::Invalid;
		case Result::CommitUncertain: return State::CommitUncertain;
		default: return State::StorageError;
		}
	}
	bool reentry(){
		if(!executing_){ return false; }
		invalidated_=true; return true;
	}
	bool pendingSave() const{ return state_==State::Pending; }
	void clearCommand(){ receiving_=false; received_=0; command_.fill(0); }
	void finish(State value){
		access_.finish(); store_.cancel(); control_.reset();
		request_={}; prepared_=false; state_=value;
		if(!store_.ready() || value==State::CommitUncertain){ halted_=true; input_.lock(); }
	}
	void cancel(){
		if(pendingSave()){ finish(State::Denied); }
		clearCommand();
	}
	void lock(){
		cancel(); input_.lock(); control_.reset(); responsePending_=false; response_={};
	}
	bool authIdle(const Observation& e) const{
		return access_.fidoIdle() && e.authIdle && !keycore::presenceActive();
	}
	bool live(const Observation& e,bool strict) const{
		return !halted_ && !invalidated_ && e.online && e.epoch.generation==generation_ && generation_ &&
			input_.valid(e.online,generation_) && input_.localReady_ && e.now-input_.sampled_<=DebounceMs &&
			authIdle(e) && input_.permission_.write() && e.keyboardReady && input_.map_.idle() &&
			(strict?input_.quiet(e.now,true,true):input_.remote(e.now)!=keycore::SplitReleaseState::Unavailable);
	}
	bool approveOnly() const{
		for(std::size_t i=0;i<Count;++i){
			if(!(Edit.keys&(1u<<i)) && (input_.scan_.raw(i) || input_.scan_.keys()[i])){ return false; }
		}
		return true;
	}
	// 通常の左右通信の応答待ち中は保留する。明示的な入力や通信異常で即時失効する。
	bool refresh(const Observation& e){
		if(!generation_ || generation_!=e.epoch.generation || !input_.refresh(e.now,e.online,generation_,authIdle(e))){
			lock(); return false;
		}
		if(receiving_ && (!live(e,false) || !input_.scan_.released() || e.now-commandStarted_>=30000)){ clearCommand(); }
		if(pendingSave()){
			if(e.now-since_>=0x80000000u){ finish(State::Denied); }
			else if(e.now-since_>=30000){ finish(State::Expired); }
			else if(!live(e,false) || !approveOnly() || !access_.poll(request_.number,e.now,input_.scan_.released())){
				finish(State::Denied);
			}
		}
		return true;
	}
	bool authorized(){
		const auto e=device_.observe();
		return executing_ && !invalidated_ && pendingSave() && !responsePending_ && e.usbIdle &&
			live(e,true) && control_.claimed(e.epoch,token_) && access_.permitted(request_.number,e.now);
	}
	bool finalCheck(const HistoryLayout& layout){
		return authorized() && store_.finalCheck(request_,layout) && authorized();
	}
	void receiveCommand(const Packet& p,const Observation& e){
		if(pendingSave() || !live(e,true) || input_.map_.transferActive()){
			clearCommand(); response_[3]=4; return;
		}
		if(p[1]!=28){
			clearCommand();
			if(!zeros(p,4)){ response_[3]=2; return; }
			receiving_=p[1]==27; commandStarted_=e.now; return;
		}
		if(!receiving_ || received_>=command_.size() || keycore::imageRead32(p.data()+4)!=received_){
			clearCommand(); response_[3]=2; return;
		}
		std::copy_n(p.data()+8,8,command_.data()+received_); received_+=8;
	}
	State reserve(const Observation& e,bool command){
		if(halted_ || !store_.ready()){ return state_==State::CommitUncertain?state_:State::StorageError; }
		if(!input_.permission_.write() || !authIdle(e)){ return State::Denied; }
		if(!live(e,true)){ return State::Busy; }
		auto guard=[&](){
			const auto next=device_.observe();
			return e.epoch==next.epoch && live(next,true);
		};
		if(command){
			if(!receiving_ || received_!=command_.size()){ return State::Invalid; }
			request_=store_.queue(generation_,command_.data(),command_.size(),guard);
		}else{
			request_=store_.save(generation_,store_.revision(),guard);
		}
		if(!request_.number){ return State::Invalid; }
		if(!access_.request(request_.number,e.now)){ store_.cancel(); request_={}; return State::Denied; }
		since_=e.now; prepared_=false; return State::Pending;
	}
	void save(const Packet& p,const Observation& e){
		const auto token=keycore::imageRead32(p.data()+8),flags=keycore::imageRead32(p.data()+12);
		if(keycore::imageRead32(p.data()+4)!=AuthBoardId || !token || flags>(p[1]==9?2u:0u) ||
			(p[1]==9 && token<=token_)){ response_[3]=2; return; }
		if(p[1]==9){
			if(pendingSave() || input_.map_.transferActive()){ response_[3]=5; return; }
			if(receiving_ && flags!=2){ response_[3]=2; return; }
			token_=token; state_=reserve(e,flags==2);
		}else if(token!=token_){ response_[3]=8; return; }
		keycore::imageWrite32(response_.data()+4,AuthBoardId);
		keycore::imageWrite32(response_.data()+8,token_);
		response_[12]=static_cast<Byte>(state_);
	}
	void dispatch(const Packet& p,const Observation& e){
		response_={}; response_[0]=1; response_[1]=p[1]; response_[2]=p[2];
		if(p[0]!=1 || p[3]){ clearCommand(); input_.map_.reset(); response_[3]=p[0]!=1?1:2; return; }
		const auto op=p[1];
		if(op>=27 && op<=29){ receiveCommand(p,e); return; }
		if(op==9 || op==10){ save(p,e); clearCommand(); return; }
		clearCommand();
		if(op>=20 && op<=22){
			response_[3]=input_.permission_.read()?store_.diagnostic(p,response_):4; return;
		}
		if(op==18 && zeros(p,4)){ cancel(); input_.lock(); return; }
		if(pendingSave() && op!=1 && op!=2 && op!=4 && op!=17 && op!=19){ response_[3]=5; return; }
		if(halted_ && op!=17 && op!=19 && op!=4){ response_[3]=4; return; }
		input_.set(p.data(),p.size(),e.online,generation_,e.now,authIdle(e),e.keyboardReady);
		if(input_.get(response_.data(),response_.size(),e.online,generation_,e.now,authIdle(e))!=response_.size()){
			lock(); return;
		}
	}
public:
	SettingsKeyboard(Port& link,Word sequence,Device& device,std::uint64_t identity,Byte configInterface)
		:device_(device),input_(link,sequence),access_(input_.permission_),control_(configInterface,AuthBoardId),
		driver_(device,*this),store_(input_.map_,driver_,identity){}
	SettingsKeyboard(const SettingsKeyboard&)=delete;
	SettingsKeyboard& operator=(const SettingsKeyboard&)=delete;
	bool boot(keycore::PresenceInput (*read)()){
		if(started_){ return false; }
		started_=true;
		halted_=!store_.boot() || !input_.configure(read);
		return !halted_;
	}
	bool halted() const{ return halted_; }
	bool beginFido(){
		if(reentry() || halted_ || !access_.beginFido()){ return false; }
		lock(); return true;
	}
	bool endFido(){ return !reentry() && access_.endFido(); }
	keycore::PresenceInput input() const{
		const auto e=device_.observe();
		return input_.input(e.now,!halted_ && e.online,e.epoch.generation);
	}
	template<class Pins> void step(Pins& pins){
		if(reentry() || halted_){ return; }
		const auto e=device_.observe();
		if(e.online!=online_ || generation_!=e.epoch.generation){
			lock();
			if(generation_!=e.epoch.generation){ token_=0; state_=State::Idle; }
			online_=e.online; generation_=e.epoch.generation;
		}
		input_.step(pins,e.now,e.online,generation_,authIdle(e),e.keyboardReady);
		refresh(e);
	}
	bool waiting() const{ return input_.waiting(device_.observe().now); }
	const keycore::Report* pending() const{ return halted_?nullptr:input_.pending(); }
	void accepted(){ if(!reentry()){ input_.accepted(); } }
	void complete(const Byte* data,std::size_t n){ if(!reentry()){ input_.complete(data,n); } }
	void retry(){ if(!reentry()){ input_.retry(); } }
	void setup(Epoch processed,keycore::UsbControlRequest request){
		if(!reentry()){ control_.setup(processed,device_.observe().epoch,request); }
	}
	void transfer(Byte endpoint,bool success,Word bytes){
		if(!reentry()){ control_.transfer(device_.observe().epoch,endpoint,success,bytes); }
	}
	// SET_REPORTのデータ・ステータスが完了した後に一度だけ呼ぶ。Flashは操作しない。
	bool received(const Byte* data,std::size_t n){
		if(reentry()){ return false; }
		const auto e=device_.observe();
		if(!data || !control_.receive(e.epoch,n) || responsePending_ || !refresh(e)){ lock(); return false; }
		Packet p;
		std::copy_n(data,p.size(),p.begin());
		responsePending_=true; dispatch(p,e);
		return responsePending_;
	}
	std::size_t send(Byte* data,std::size_t capacity){
		if(reentry()){ return 0; }
		const auto e=device_.observe();
		if(!data || capacity<response_.size() || !responsePending_ || !refresh(e) || !control_.sending(e.epoch)){
			lock(); return 0;
		}
		const auto op=response_[1];
		if((op==2 || op==11 || op==12 || (op>=20 && op<=22)) && !input_.permission_.read()){
			std::fill(response_.begin()+4,response_.end(),0); response_[3]=4;
		}
		// SETとGETの間で許可が消えた場合も過去の許可状態を返さない。
		if(op==1 && !response_[3] && !input_.permission_.write()){ response_[8]=0; }
		if(op==17 && !response_[3]){
			response_[4]=input_.permission_.basic();
			response_[5]=(input_.permission_.basic() && !input_.permission_.write()) || access_.waiting();
			response_[6]=input_.permission_.write(); response_[7]=static_cast<Byte>(state_);
			keycore::imageWrite32(response_.data()+8,pendingSave()?access_.remaining(e.now):input_.permission_.remaining(e.now));
		}
		if((op==9 || op==10) && !response_[3]){ response_[12]=static_cast<Byte>(state_); }
		std::copy(response_.begin(),response_.end(),data); responsePending_=false;
		control_.reply(e.epoch,data,response_.size(),pendingSave()?token_:0);
		response_={};
		return response_.size();
	}
	// 外側タスクからのみ呼ぶ。1回のEP0完了を1回だけ消費し、終了時にも失効させる。
	bool execute(){
		if(reentry() || !pendingSave() || responsePending_){ return false; }
		const auto e=device_.observe();
		if(!refresh(e) || !pendingSave() || !access_.claimed() || !e.usbIdle || !live(e,true) ||
			!control_.claim(e.epoch,token_)){ return false; }
		executing_=true;
		auto guard=[&](){ return authorized(); };
		const auto result=prepared_?store_.advance(request_,guard):store_.confirm(request_,true,guard);
		executing_=false; control_.reset();
		if(result==Result::Pending && !invalidated_){ prepared_=true; }
		else{
			if(invalidated_ && result==Result::Saved){ finish(State::CommitUncertain); }
			else{ finish(result==Result::Pending?State::Denied:outcome(result)); }
		}
		if(invalidated_){ invalidated_=false; lock(); }
		return true;
	}
};
}

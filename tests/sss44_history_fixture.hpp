#pragma once
#include "../keycore/examples/sss44/settings_store.hpp"

namespace fg_history {
using namespace sss44;
using namespace keycore;
using L=HistoryLayout;
using Byte=std::uint8_t;
using Word=std::uint32_t;
using Memory=std::array<Byte,L::End-L::Begin>;
using Image=HistoryMapping::Image;
struct Device {
	Memory& data;
	L actual{AuthBoardId,0xef4018,L::Size,0x80000,0x102000,0x3fe000,L::Begin,L::End,L::Size-L::Page,true,true,true,0x500000,0x600000,true};
	bool occupied=false,core=true,failed=false,allowed=true;
	unsigned enters=0,reads=0,steps=0,erases=0,programs=0,failRead=0,failEnter=0,failLeave=0;
	unsigned observations=0,failEvidence=0;
	unsigned cutStep=0,cutBytes=0,revokeStep=0,badStep=0,afterCommit=0;
	bool onCore0() const{ return core; }
	FlashEnter enter(){
		CHECK(!occupied);
		if(++enters==failEnter){ return FlashEnter::Busy; }
		occupied=true; return FlashEnter::Acquired;
	}
	bool leave(){
		CHECK(occupied);
		occupied=false; return failLeave!=enters;
	}
	bool evidence(L& e){ e=actual; return occupied && ++observations!=failEvidence; }
	bool read(std::size_t addr,Byte* out,std::size_t n){
		CHECK(occupied && !failed && out && n && addr>=L::Begin && addr<L::End &&
			n<=L::End-addr && n<=L::Sector-addr%L::Sector);
		if(++reads==failRead){ return false; }
		std::copy_n(data.data()+addr-L::Begin,n,out); return true;
	}
	bool step(std::size_t addr,const Byte* bytes,std::size_t n){
		CHECK(occupied && !failed && addr>=L::Begin && addr<L::Begin+2*L::Bank && !(addr%n));
		if(++steps==revokeStep){ allowed=false; }
		if(!allowed){ return false; }
		if(bytes){ ++programs; }else{ ++erases; }
		auto* p=data.data()+addr-L::Begin;
		const bool cut=steps==cutStep;
		for(std::size_t i=0;i<(cut?cutBytes:n);++i){
			if(bytes){ CHECK(p[i]==255); }
			p[i]=bytes?bytes[i]:255;
		}
		if(badStep==steps){ p[5]^=1; }
		if(afterCommit==steps){ allowed=false; }
		failed=cut;
		return !cut;
	}
	bool erase(std::size_t addr,std::size_t n){
		CHECK(n==L::Sector);
		return step(addr,nullptr,n);
	}
	bool program(std::size_t addr,const Byte* in,std::size_t n){
		CHECK(n==L::Page && in);
		return step(addr,in,n);
	}
};
using Store=SettingsStore<Device>;
using Result=Store::Result;
using Source=Store::Source;
using Plan=Store::Request;
using Operation=HistoryEditKind;
using Status=HistoryEditStatus;
struct Rig {
	Device device;
	RamMapping ram;
	Store store{ram,device,17};
	HistoryMapping mapping{ram};
	HistoryMapping::Legacy legacy{};
	Image captured{};
	struct Guard {
		Device& d;
		bool operator()() const{ return d.allowed; }
	} guard{device};
	explicit Rig(Memory& data):device{data}{}
	void boot(Word revision){
		CHECK(store.boot() && store.ready() && store.revision()==revision && !store.pending() && !device.occupied);
		CHECK(!store.boot());
	}
	Plan save(){ return store.save(31,store.revision(),guard); }
	Result finish(Plan request){
		CHECK(request.number);
		auto r=store.confirm(request,true,guard);
		for(unsigned i=0;r==Result::Pending;++i){
			CHECK(i<120 && store.pending() && !device.occupied);
			const auto n=device.steps;
			r=store.advance(request,guard);
			CHECK(device.steps-n<=1 && !device.occupied);
		}
		CHECK(!store.pending());
		return r;
	}
	void set(Byte usage){
		ConfigPacket p{1,3},response{};
		write16(p.data()+4,KeyCount-1); p[6]=4; p[8]=usage;
		CHECK(ram.exchange(p,response,1,42,true,true) && !response[3]);
	}
	const Image& image(){
		CHECK(mapping.capture(legacy,captured));
		return captured;
	}
	void edit(Operation kind,Word id,Byte name=0,bool protect=false,Word evict=0){
		HistoryEditRequest command{kind,id,evict,protect,static_cast<Byte>(name!=0),{{name}}};
		Status status{};
		auto r=store.edit(31,store.revision(),command,status,guard);
		CHECK(status==Status::Ready && r.number && finish(r)==Result::Saved);
	}
};
}

#pragma once
#include "se050_bus.hpp"
#include <algorithm>
#include <array>

namespace keycore {
namespace nxp_detail {
// NXPのCコールバックへ型を消去して接続する。公開のデバイス操作には使用しない。
struct Io {
	void* context;
	bool (*send)(void*,const std::uint8_t*,std::size_t);
	bool (*receive)(void*,std::uint8_t*,std::size_t);
	std::uint32_t (*us)(void*);
};
// NXPのグローバル状態と同じ単位で、別インスタンスからのDPD再入も防ぐ。
inline bool& inUse(){ static bool active=false; return active; }
struct Lease {
	Lease(){ inUse()=true; }
	~Lease(){ inUse()=false; }
};
bool probe(Io io,const std::array<std::uint8_t,7>& expected);
}

// 専有中の新しい接続で同期とアプレット選択・版照合だけを行う。
// 版が一致しても個体認証は成立しない。鍵操作用のWireに変換しない。
template<class Port> class Se050T1Probe {
	using Bus=Se050Bus<Port>;
	Port& port_;
	Bus bus_;
	std::uint32_t session_=0;
	static Se050T1Probe& self(void* ptr){ return *static_cast<Se050T1Probe*>(ptr); }
	static bool send(void* ptr,const std::uint8_t* bytes,std::size_t n){
		auto& p=self(ptr);
		return p.bus_.send(p.session_,bytes,n);
	}
	static bool receive(void* ptr,std::uint8_t* bytes,std::size_t n){
		auto& p=self(ptr);
		typename Bus::Buffer buffer;
		if(!p.bus_.receive(p.session_,buffer,n)){ return false; }
		std::copy_n(buffer.data(),n,bytes);
		return true;
	}
	static std::uint32_t us(void* ptr){ return self(ptr).port_.us(); }
public:
	explicit Se050T1Probe(Port& port):port_(port),bus_(port){}
	bool check(const std::array<std::uint8_t,7>& expected){
		if(!port_.owner() || nxp_detail::inUse() || session_ || expected[0]!=3 || !(expected[4]&2)){ return false; }
		nxp_detail::Lease lease;
		session_=bus_.powerCycle();
		if(!session_){ return false; }
		const bool ok=nxp_detail::probe({this,send,receive,us},expected) && bus_.current(session_);
		bus_.close(session_);
		session_=0;
		return ok;
	}
};
}

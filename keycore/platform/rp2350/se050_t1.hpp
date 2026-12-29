#pragma once
#include "se050_bus.hpp"
#include <algorithm>
#include <array>

namespace keycore {
class Se050AesSession;
template<class Port> class Se050T1Element;
namespace nxp_detail {
// NXPのCコールバックへ型を消去して接続する。公開のデバイス操作には使用しない。
struct Io {
	void* context;
	bool (*send)(void*,const std::uint8_t*,std::size_t);
	bool (*receive)(void*,std::uint8_t*,std::size_t);
	std::uint32_t (*us)(void*);
	bool (*current)(void*);
};
// NXPのグローバル状態と同じ単位で、別インスタンスからのDPD再入も防ぐ。
inline bool& inUse(){ static bool active=false; return active; }
struct Lease {
	Lease(){ inUse()=true; }
	~Lease(){ inUse()=false; }
};
// 選択されたアプレットへの経路。AESKeyセッション以外に生の転送を許可しない。
class Selected;
using Visit=bool(*)(void*,Selected&);
class Selected {
	friend class keycore::Se050AesSession;
	friend bool probe(Io,const std::array<std::uint8_t,7>&,void*,Visit);
	Selected()=default;
	bool closed_=false;
	bool current() const;
	bool transfer(const std::uint8_t*,std::size_t,std::uint8_t*,std::size_t,std::size_t&);
	void close(){ closed_=true; }
	Selected(const Selected&)=delete;
	Selected& operator=(const Selected&)=delete;
};
bool probe(Io io,const std::array<std::uint8_t,7>& expected,void* context,Visit visit);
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
	static bool current(void* ptr){
		auto& p=self(ptr);
		return p.bus_.current(p.session_) && p.port_.powered() && p.port_.configured() && !p.port_.fault();
	}
	struct Disconnect {
		Se050T1Probe& probe;
		bool protectedLink;
		~Disconnect(){
			if(probe.session_){ probe.bus_.close(probe.session_); }
			// 暗号セッションは失敗時もDPDに戻し、チップ内のセッションを引き継がない。
			if(protectedLink && probe.port_.owner()){ probe.port_.powerDown(); }
			probe.session_=0;
		}
	};
public:
	explicit Se050T1Probe(Port& port):port_(port),bus_(port){}
	bool check(const std::array<std::uint8_t,7>& expected){ return run(expected,nullptr,nullptr); }
private:
	friend class Se050T1Element<Port>;
	bool run(const std::array<std::uint8_t,7>& expected,void* context,nxp_detail::Visit visit){
		if(!port_.owner() || nxp_detail::inUse() || session_ || expected[0]!=3 || !(expected[4]&2)){ return false; }
		nxp_detail::Lease lease;
		Disconnect close{*this,visit!=nullptr};
		session_=bus_.powerCycle();
		return session_ && nxp_detail::probe({this,send,receive,us,current},expected,context,visit) && current(this);
	}
};
}

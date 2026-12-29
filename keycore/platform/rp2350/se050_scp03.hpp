#pragma once
#include "../../auth/element/se050.hpp"
#include "../../auth/secret/secret_buffer.hpp"
#include <cstddef>

namespace keycore {
// 一回限りの評価用AESKeyセッション。鍵の取得元と、選択済みアプレットへの経路を分ける。
// 両方ともこのオブジェクトより長寿命で、専有中のSecure側コアからのみ呼び出す。
class Se050AesSession {
	friend class Se050P256<Se050AesSession>;
	using Byte=std::uint8_t;
	struct State;
	alignas(std::max_align_t) Byte storage_[768]{};
	State* state_=nullptr;
	const Se050Profile profile_;
	void* port_;
	void* keys_;
	bool (*current_)(void*);
	bool (*transfer_)(void*,const Byte*,std::size_t,Byte*,std::size_t,std::size_t&);
	void (*release_)(void*);
	bool (*active_)(void*,const Se050Profile&);
	bool (*acquire_)(void*,const Se050Profile&,SecretBuffer<16>&,SecretBuffer<8>&);
	bool attempted_=false,ready_=false,stopped_=false,busy_=false;
	bool current() const;
	bool send(const Byte*,std::size_t,Byte*,std::size_t,std::size_t&);
	bool exchange(const Byte*,std::size_t,Byte*,std::size_t,std::size_t&);
	bool begin();
public:
	template<class Port,class Keys> Se050AesSession(Port& port,Keys& keys,const Se050Profile& profile)
		:profile_(profile),port_(&port),keys_(&keys),
		current_([](void* p){ return static_cast<Port*>(p)->current(); }),
		transfer_([](void* p,const Byte* tx,std::size_t n,Byte* rx,std::size_t cap,std::size_t& len){
			return static_cast<Port*>(p)->transfer(tx,n,rx,cap,len);
		}),
		release_([](void* p){ static_cast<Port*>(p)->close(); }),
		active_([](void* p,const Se050Profile& v){ return static_cast<Keys*>(p)->active(v); }),
		acquire_([](void* p,const Se050Profile& v,SecretBuffer<16>& key,SecretBuffer<8>& challenge){
			return static_cast<Keys*>(p)->acquire(v,key,challenge);
		}){}
	Se050AesSession(const Se050AesSession&)=delete;
	Se050AesSession& operator=(const Se050AesSession&)=delete;
	~Se050AesSession(){ busy_=false; close(); }
	bool open();
	bool authenticated(const ElementIdentity& id,const std::array<Byte,16>& session);
	void close();
};
}

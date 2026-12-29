#pragma once
#include "../../auth/element/fido_element.hpp"

namespace keycore { namespace rp2350 {
// 版、操作、予約の3 Bに続き、資格情報IDのSHA-256、認証器データ、clientDataHashを置く。
// NSとの境界にポインタやC++オブジェクトの内部表現を渡さない。
using AssertionPacket=std::array<std::uint8_t,104>;
using AssertionReply=std::array<std::uint8_t,73>;

// Secure側の単一実行主体から呼ぶ。Registryは保護された現在の登録情報を引く。
// 個体、用途、世代、UV、物理承認、USB失効はFidoElementとAuthorityが操作直前まで再検査する。
template<class Service,class Registry> class AssertionGateway {
	Service& service_;
	Registry& registry_;
	std::uint32_t last_=0, active_=0;
	bool busy_=false, cancelled_=false;
public:
	AssertionGateway(Service& service,Registry& registry):service_(service),registry_(registry){}
	AssertionGateway(const AssertionGateway&)=delete;
	AssertionGateway& operator=(const AssertionGateway&)=delete;
	std::uint32_t begin(const AssertionPacket& packet){
		if(busy_ || active_ || last_==UINT32_MAX || packet[0]!=1 || packet[1]!=1 || packet[2]){ return 0; }
		busy_=true; cancelled_=false;
		ElementHash credential{},client{};
		std::array<std::uint8_t,37> data{};
		std::copy_n(packet.begin()+3,credential.size(),credential.begin());
		std::copy_n(packet.begin()+35,data.size(),data.begin());
		std::copy_n(packet.begin()+72,client.size(),client.begin());
		ElementHandle handle{};
		if(registry_.find(credential,handle) && !cancelled_ && handle.key.credential==credential &&
			service_.beginAssertion(handle,data,client,30000)){
			if(cancelled_){ service_.cancel(); }else{ active_=++last_; }
		}
		busy_=false;
		return active_;
	}
	// 0は拒否、1は待機中、2だけが1回限りの公開署名。チップ障害を外部に詳報しない。
	std::uint32_t poll(std::uint32_t ticket,AssertionReply& reply){
		reply={};
		if(busy_ || !active_ || active_!=ticket){ return 0; }
		busy_=true;
		ElementOutput out{};
		const auto result=service_.poll(out);
		busy_=false;
		if(cancelled_){ return 0; }
		if(result==ElementResult::Waiting){ return 1; }
		active_=0;
		if(result!=ElementResult::Signed || !out.signature.size || out.signature.size>out.signature.der.size()){ return 0; }
		reply[0]=static_cast<std::uint8_t>(out.signature.size);
		std::copy_n(out.signature.der.begin(),out.signature.size,reply.begin()+1);
		return 2;
	}
	// 切断・期限切れはSecure側でも監視し、NSからの次の要求に依存せず取り消す。
	void cancel(){ cancelled_=true; active_=0; service_.cancel(); }
};

// 2関数の実体はSecure側のボード結合で提供する。既定で許可する代替実装を持たない。
std::uint32_t secureBegin(const AssertionPacket&);
std::uint32_t securePoll(std::uint32_t,AssertionReply&);
} }

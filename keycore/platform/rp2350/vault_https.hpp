#pragma once
#include "tls_relay.hpp"
#include "vault_password.hpp"
#include "../../auth/transport/manager_client_exchange.hpp"

namespace keycore { namespace rp2350 {
// 0130。単一のPaired HTTPS要求を保護側で受け付け、登録と同じ1件だけを開く。
// Policyは信頼済みの時刻・登録・承認・再認証・失効を供給する。ホストの本文では設定しない。
template<std::size_t Slots,class Vault,class Policy,class Rng> class VaultHttps {
	using Peer=ManagerClientPeer;
	using Kind=ManagerClientResource;
	using Result=ManagerTlsResult;
	using Fingerprint=ManagerClientFingerprint;
	using Gate=ManagerClientExchange<Slots,2048,256>;
	using Port=VaultPassword<Slots,Vault>;
	using Registry=ManagerClientRegistry<Slots>;
	using Byte=std::uint8_t;
	using Size=std::size_t;
	static_assert(ManagerHttpResponse::MaxHeader+256+2*32<=TlsFrameCodec::Capacity,"complete TLS response must fit");
	ManagerAccess& access_;
	Policy& policy_;
	Rng& rng_;
	Gate gate_;
	Port port_;
	Peer peer_{};
	VaultDataBinding target_{};
	SecretBuffer<2049> input_;
	bool started_=false,used_=false;

	template<class Guard> auto live(ManagerTlsMbedTls& tls,Guard guard){
		return [this,&tls,guard](const Peer& p){
			Fingerprint f;
			return guard() && p.channel==peer_.channel && p.generation==peer_.generation &&
				p.transport==ManagerTransport::PairedEncrypted && p.fingerprint==peer_.fingerprint &&
				tls.clientFingerprint(f) && f==p.fingerprint && policy_.current(p,target_) && guard();
		};
	}
	auto load(){ return [this](typename Registry::Image& out){ return policy_.load(out); }; }
	auto clock(){ return [this](){ return policy_.now(); }; }
	template<class Live> auto lease(Live online){
		return [this,online](const Peer& p,Kind kind,std::uint64_t id)->std::uint64_t{
			if(kind!=Kind::Password || id!=target_.record || !online(p)){ return 0; }
			if(!started_){
				started_=true;
				auto verify=[&](auto allowed,auto use){ return policy_.authorize(p,target_,allowed,use); };
				if(!port_.open(p,target_,{5000,10000},clock(),online,load(),policy_,verify,rng_)){ return 0; }
				used_=true;
			}
			if(!used_ || !policy_.ownerCurrent() || !online(p)){ return 0; }
			return port_.lease(p,kind,id,policy_.now(),online,load());
		};
	}
	template<class Live> [[gnu::noinline]] bool execute(ManagerTlsMbedTls& tls,Live online){
		auto read=[&](ManagerOperation operation,std::uint64_t id,Byte* out,Size cap,Size& n,auto guard){
			return port_.read(peer_,operation,id,out,cap,n,clock(),online,load(),guard);
		};
		if(!gate_.execute(clock(),online,load(),lease(online),read)){ return false; }
		// この経路では部分書込みや次回への平文持越しを許さず、失敗時に枠全体を破棄する。
		using Sent=ManagerClientSend;
		auto write=[&](const Byte* data,Size n,Size& done){
			return tls.write(data,n,done)==Result::Ready && done==n?Sent::Written:Sent::Failed;
		};
		return gate_.step(clock(),online,load(),lease(online),write)==Sent::Written && gate_.awaitingDelivery();
	}
public:
	VaultHttps(ManagerAccess& access,Vault& vault,Policy& policy,Rng& rng)
		:access_(access),policy_(policy),rng_(rng),gate_(access),port_(access,vault){}
	VaultHttps(const VaultHttps&)=delete;
	VaultHttps& operator=(const VaultHttps&)=delete;
	template<class Guard> bool begin(ManagerTlsMbedTls& tls,const TlsConnection& session,Guard guard){
		if(peer_.channel || started_ || !session.channel || !guard() || !tls.clientFingerprint(peer_.fingerprint)){ return false; }
		peer_.channel=session.channel; peer_.generation=access_.generation(); peer_.transport=ManagerTransport::PairedEncrypted;
		target_=policy_.target(peer_);
		return vault_data_detail::valid(target_) && target_.record<=Vault::capacity() &&
			gate_.begin(peer_,policy_.now(),policy_.http(peer_),live(tls,guard),load());
	}
	template<class Guard> bool current(ManagerTlsMbedTls& tls,Guard guard){
		return gate_.receivingValid(policy_.now(),live(tls,guard),load());
	}
	template<class Guard> Result process(ManagerTlsMbedTls& tls,const TlsRelayBio& io,Guard guard){
		if(!current(tls,guard)){ return Result::Failed; }
		Size n=0;
		const auto status=tls.read(input_.data(),input_.size(),n);
		if(status!=Result::Ready){ input_.clear(); return status; }
		auto online=live(tls,guard);
		const auto request=gate_.append(policy_.now(),reinterpret_cast<const char*>(input_.data()),n,online);
		input_.clear();
		if(request==ManagerHttpResult::Incomplete){ return Result::Pending; }
		return request==ManagerHttpResult::Ok && io.empty() && !io.written() && execute(tls,online)?
			Result::Ready:Result::Failed;
	}
	template<class Guard> bool complete(ManagerTlsMbedTls& tls,Guard guard){
		// 完了は暗号文の引渡しを許可する時点。ネットワークの着信確認には使用しない。
		auto online=live(tls,guard);
		return used_ && gate_.complete(true,clock(),online,load(),lease(online));
	}
	void close(){
		input_.clear(); gate_.close(); port_.close(); peer_={}; target_={}; policy_.close();
	}
};
}}

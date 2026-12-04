#pragma once
#include <cstdint>
namespace keycore {
// USB・管理モード・個体信頼登録の内部世代を拘束する。外部要求から生成してはならない。
struct ManagerTlsLinkEpoch {
	std::uint32_t usb=0,mode=0,trust=0;
	bool valid() const{ return usb && mode && trust; }
	bool matches(const ManagerTlsLinkEpoch& other) const{ return usb==other.usb && mode==other.mode && trust==other.trust; }
};
// TLSハンドシェイクの期限と信頼喪失を共通管理する。PCBの破棄とHTTP失効通知は呼出し側が担当する。
// 信頼世代は内部の個体証明書登録を確認した時だけ非ゼロとする。TLS成立自体を信頼登録の証拠にしない。
template<class Tls,std::uint32_t HandshakeTimeout=5000> class ManagerTlsLink {
	static_assert(HandshakeTimeout>0 && HandshakeTimeout<0x80000000u,"invalid handshake timeout");
	Tls& tls_;
	ManagerTlsLinkEpoch epoch_{};
	std::uint32_t started_=0,last_=0;
	enum class State : std::uint8_t { Idle, Handshake, Established } state_=State::Idle;
public:
	using Result=decltype(static_cast<Tls*>(nullptr)->handshake());
	explicit ManagerTlsLink(Tls& tls):tls_(tls){}
	ManagerTlsLink(const ManagerTlsLink&)=delete;
	ManagerTlsLink& operator=(const ManagerTlsLink&)=delete;
	~ManagerTlsLink(){ stop(); }
	void stop(){ tls_.close(); epoch_={}; state_=State::Idle; started_=last_=0; }
	// startは既存TLSアダプターへの証明書・乱数・BIOの設定だけを行う。
	template<class Start> bool begin(const ManagerTlsLinkEpoch& epoch,std::uint32_t now,Start start){
		if(state_!=State::Idle){ return false; }
		if(!epoch.valid()){ return false; }
		if(!start(tls_)){ stop(); return false; }
		epoch_=epoch; started_=last_=now; state_=State::Handshake; return true;
	}
	// ハンドシェイク後も同じ世代と単調時計を要求する。HTTPの期限は既存HTTP交換層で管理する。
	bool live(const ManagerTlsLinkEpoch& epoch,std::uint32_t now){
		if(state_==State::Idle){ return false; }
		if(!epoch.valid() || !epoch_.matches(epoch) || now-last_>=0x80000000u || (state_==State::Handshake && now-started_>=HandshakeTimeout)){ stop(); return false; }
		last_=now; return true;
	}
	Result poll(const ManagerTlsLinkEpoch& epoch,std::uint32_t now){
		if(!live(epoch,now)){ return Result::Failed; }
		if(state_==State::Established){ if(tls_.established()){ return Result::Ready; } stop(); return Result::Failed; }
		const auto result=tls_.handshake();
		if(result==Result::Pending){ return result; }
		if(result==Result::Ready && tls_.established()){ state_=State::Established; return result; }
		stop(); return Result::Failed;
	}
	// VerifiedHttpsの発行直前に呼ぶ。利用者認証は別の既存境界で行う。
	bool authorized(const ManagerTlsLinkEpoch& epoch,std::uint32_t now){ if(!live(epoch,now) || state_!=State::Established){ return false; } if(!tls_.established()){ stop(); return false; } return true; }
};
}

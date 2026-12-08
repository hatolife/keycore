#pragma once
#include <split.hpp>
#include <keycore/split_release_state.hpp>
#include <array>
namespace keycore {
enum class SplitKind:std::uint8_t { Poll=1, State=2 };
constexpr std::uint8_t SplitMaxDebounceMs=100;
inline std::uint16_t splitCrc(const std::uint8_t* bytes,std::size_t size){
	std::uint16_t crc=0xffff;
	for(std::size_t i=0;i<size;++i){ crc^=static_cast<std::uint16_t>(bytes[i])<<8; for(unsigned n=0;n<8;++n){ if(crc&0x8000){ crc=static_cast<std::uint16_t>((crc<<1)^0x1021); }else{ crc=static_cast<std::uint16_t>(crc<<1); } } }
	return crc;
}
// 通信内容を全キーのビット列に限定する。認証イベントは含めない。
template<std::size_t N> struct SplitFrame {
	static_assert(N>0 && N<=65535,"invalid split key count");
	static constexpr std::size_t Size=12+(N+7)/8;
	using Wire=std::array<std::uint8_t,Size>;
	using Keys=std::array<bool,N>;
	SplitKind kind=SplitKind::Poll;
	std::uint32_t sequence=0;
	Keys keys{};
	std::uint8_t version=1;
	bool rawReleased=false;
	std::uint8_t debounceMs=0;
	Wire encode() const{
		Wire w{}; w[0]='K'; w[1]='S'; w[2]=version; w[3]=static_cast<std::uint8_t>(kind);
		if((version==2 || version==3) && kind==SplitKind::State && rawReleased){ w[3]|=0x80u; }
		for(unsigned i=0;i<4;++i){ w[4+i]=static_cast<std::uint8_t>(sequence>>(8*i)); }
		w[8]=static_cast<std::uint8_t>(N); w[9]=static_cast<std::uint8_t>(N>>8);
		if(kind==SplitKind::State){ for(std::size_t i=0;i<N;++i){ if(keys[i]){ w[10+i/8]|=static_cast<std::uint8_t>(1u<<(i%8)); } } }
		else if(version==3){ w[10]=debounceMs; }
		const auto crc=splitCrc(w.data(),Size-2); w[Size-2]=static_cast<std::uint8_t>(crc); w[Size-1]=static_cast<std::uint8_t>(crc>>8); return w;
	}
	static bool decode(const Wire& w,SplitFrame& out){
		const auto kind=static_cast<std::uint8_t>(w[3]&0x7fu);
		const bool raw=(w[3]&0x80u)!=0;
		if(w[0]!='K' || w[1]!='S' || (w[2]<1 || w[2]>3 || (w[2]==3 && N<8)) || (kind!=1 && kind!=2) || (raw && (w[2]<2 || kind!=2)) || (static_cast<unsigned>(w[8])|(static_cast<unsigned>(w[9])<<8))!=N){ return false; }
		const auto crc=splitCrc(w.data(),Size-2); if(w[Size-2]!=(crc&0xffu) || w[Size-1]!=(crc>>8)){ return false; }
		const bool config=w[2]==3 && kind==1;
		if(config){
			if(!w[10] || w[10]>SplitMaxDebounceMs){ return false; }
			for(std::size_t i=11;i<Size-2;++i){ if(w[i]){ return false; } }
		}else{ for(std::size_t i=N;i<((N+7)/8)*8;++i){ if(w[10+i/8]&(1u<<(i%8))){ return false; } } }
		SplitFrame candidate; candidate.kind=static_cast<SplitKind>(kind); candidate.version=w[2]; candidate.rawReleased=raw;
		for(unsigned i=0;i<4;++i){ candidate.sequence|=static_cast<std::uint32_t>(w[4+i])<<(8*i); }
		if(config){ candidate.debounceMs=w[10]; }
		else{ for(std::size_t i=0;i<N;++i){ candidate.keys[i]=(w[10+i/8]&(1u<<(i%8)))!=0; if((candidate.kind==SplitKind::Poll || raw) && candidate.keys[i]){ return false; } } }
		out=candidate; return true;
	}
};
// 固定長フレームをストリームから抽出し、破損後も次の正常フレームへ復帰する。
template<std::size_t N> class SplitReader {
	using Frame=SplitFrame<N>;
	typename Frame::Wire bytes_{};
	std::size_t used_=0;
public:
	void reset(){ used_=0; }
	bool push(std::uint8_t byte,Frame& out,bool* invalid=nullptr){
		if(invalid){ *invalid=false; }
		if(!used_ && byte!='K'){ if(invalid){ *invalid=true; } return false; }
		bytes_[used_++]=byte;
		if(used_<bytes_.size()){ return false; }
		if(Frame::decode(bytes_,out)){ reset(); return true; }
		if(invalid){ *invalid=true; }
		std::size_t start=1; while(start<used_ && bytes_[start]!='K'){ ++start; }
		for(std::size_t i=start;i<used_;++i){ bytes_[i-start]=bytes_[i]; } used_-=start; return false;
	}
};
// マスターが発行した未完了の要求と一致する応答だけを採用する。
template<std::size_t N> class SplitMaster {
	using Frame=SplitFrame<N>;
	typename Frame::Keys state_{};
	RemoteKeys remote_;
	std::uint32_t sequence_, since_=0, replyTimeout_, linkTimeout_;
	bool pending_=false, snapshotValid_=false, rawReleased_=false;
	const bool requestRawRelease_;
	std::uint32_t lastSnapshot_=0,previousSince_=0;
	bool pendingRelease_=false,faulted_=false;
	std::uint8_t requestedDebounce_=0,requestVersion_=1;
	void clearSnapshot(){ snapshotValid_=false; rawReleased_=false; }
public:
	SplitMaster(std::size_t offset,std::uint32_t replyTimeout,std::uint32_t linkTimeout,std::uint32_t initialSequence=0,bool requestRawRelease=false,bool cancelReleased=false):remote_(state_.data(),N,offset,cancelReleased),sequence_(initialSequence),replyTimeout_(replyTimeout),linkTimeout_(linkTimeout),requestRawRelease_(requestRawRelease){}
	SplitMaster(const SplitMaster&)=delete;
	SplitMaster& operator=(const SplitMaster&)=delete;
	bool poll(std::uint32_t now,Frame& out,std::uint8_t debounceMs=0){
		if(debounceMs>SplitMaxDebounceMs || (debounceMs && (!requestRawRelease_ || N<8))){ return false; }
		if(pending_ && now-since_<replyTimeout_){ return false; }
		if(pending_ || requestedDebounce_!=debounceMs){ invalidateSnapshot(); }
		requestedDebounce_=debounceMs;
		pendingRelease_=remoteRawState(now)==SplitReleaseState::Released; previousSince_=since_; faulted_=false;
		pending_=true; since_=now; out=Frame{}; out.sequence=++sequence_; if(requestRawRelease_){ out.version=2; }
		if(debounceMs){ out.version=3; out.debounceMs=debounceMs; } requestVersion_=out.version; return true;
	}
	// 右側の全キー解放は有効な最新応答でのみ判断する。通信断による解放とは区別する。
	bool remoteReleased(std::uint32_t now) const{
		if(pending_ || !snapshotValid_ || now-lastSnapshot_>=linkTimeout_){ return false; }
		for(bool down:state_){ if(down){ return false; } }
		return true;
	}
	// v2の生入力解放証拠は要求送信時からの経過時間でも制限する。
	bool remoteRawReleased(std::uint32_t now) const{ return requestRawRelease_ && rawReleased_ && now-since_<linkTimeout_ && remoteReleased(now); }
	// 鮮度内の明示的な非解放と、応答欠落・古い証拠を区別する。
	bool remoteRawActive(std::uint32_t now) const{ return requestRawRelease_ && snapshotValid_ && !rawReleased_ && now-lastSnapshot_<linkTimeout_; }
	// 既存の厳密な全解放判定とは別に、正常な応答待ちだけを区別する。
	SplitReleaseState remoteRawState(std::uint32_t now) const{
		if(faulted_){ return SplitReleaseState::Unavailable; }
		if(remoteRawReleased(now)){ return SplitReleaseState::Released; }
		if(pending_ && pendingRelease_ && now-since_<replyTimeout_ && now-previousSince_<linkTimeout_ && now-lastSnapshot_<linkTimeout_){ return SplitReleaseState::Waiting; }
		return SplitReleaseState::Unavailable;
	}
	void receiveByte(){ clearSnapshot(); if(!pending_){ invalidateSnapshot(); } }
	void invalidateSnapshot(){ clearSnapshot(); pendingRelease_=false; faulted_=true; }
	void cancelPoll(){ pending_=false; invalidateSnapshot(); }
	template<class Emit> void tick(std::uint32_t now,Emit emit){ if(pending_ && now-since_>=replyTimeout_){ cancelPoll(); } if(now-lastSnapshot_>=linkTimeout_){ clearSnapshot(); pendingRelease_=false; } remote_.tick(now,linkTimeout_,emit); }
	template<class Emit> bool receive(const Frame& f,std::uint32_t now,Emit emit){
		tick(now,emit); if(!pending_ || f.kind!=SplitKind::State || f.sequence!=sequence_ || f.version!=requestVersion_ || f.debounceMs){ invalidateSnapshot(); return false; }
		pending_=false; pendingRelease_=false; snapshotValid_=remote_.snapshot(f.keys.data(),N,now,emit); lastSnapshot_=now; rawReleased_=snapshotValid_ && f.version>=2 && f.rawReleased; return snapshotValid_;
	}
};
}

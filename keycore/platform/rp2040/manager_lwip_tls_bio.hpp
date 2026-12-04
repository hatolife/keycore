#pragma once
#include <lwip/tcp.h>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <climits>
namespace keycore {
// TLSのBIOとlwIP raw TCPの間の暗号文境界。NO_SYSの単一実行文脈でのみ使用する。
// PCBとpbufは呼出し側が所有する。失効時にはTLSを破棄し、PCBをabortしてからdetachする。
// WantRead/WantWrite/FailureにはTLSライブラリの負の戻り値を指定する。
// 実lwIPでは広告したTCP受信窓を収容する。模擬ポートでは従来の既定値を使用する。
#if defined(TCP_WND)
constexpr std::size_t ManagerLwipTlsReceiveCapacity=TCP_WND>4096u?TCP_WND:4096u;
#else
constexpr std::size_t ManagerLwipTlsReceiveCapacity=4096u;
#endif
template<int WantRead,int WantWrite,int Failure,std::size_t Capacity=ManagerLwipTlsReceiveCapacity> class ManagerLwipTlsBio {
	static_assert(Capacity>0 && Capacity<=UINT16_MAX,"invalid receive capacity");
#if defined(TCP_WND)
	static_assert(Capacity>=TCP_WND,"TLS BIO cannot hold advertised TCP window");
#endif
	static_assert(WantRead<0 && WantWrite<0 && Failure<0 && WantRead!=WantWrite && WantRead!=Failure && WantWrite!=Failure,"invalid BIO errors");
	struct tcp_pcb* pcb_=nullptr;
	std::uint8_t data_[Capacity]{};
	std::size_t head_=0,used_=0,unacked_=0;
	bool failed_=false;
	int fail(){ failed_=true; return Failure; }
public:
	ManagerLwipTlsBio()=default;
	ManagerLwipTlsBio(const ManagerLwipTlsBio&)=delete;
	ManagerLwipTlsBio& operator=(const ManagerLwipTlsBio&)=delete;
	~ManagerLwipTlsBio(){ detach(); }
	bool attach(struct tcp_pcb* pcb){ if(!pcb || pcb_ || failed_){ return false; } pcb_=pcb; return true; }
	void detach(){ pcb_=nullptr; head_=used_=unacked_=0; failed_=false; volatile std::uint8_t* p=data_; for(std::size_t i=0;i<Capacity;++i){ p[i]=0; } }
	bool live() const{ return pcb_ && !failed_; }
	std::size_t buffered() const{ return used_; }
	bool drained() const{ return live() && !unacked_; }
	// ERR_MEMではpbufを解放せずlwIPの再配送に任せる。受信窓の更新はBIOで消費した時だけ行う。
	err_t receive(const struct pbuf* p){
		if(!live() || !p || !p->tot_len || p->tot_len>Capacity){ fail(); return ERR_VAL; }
		const std::size_t total=p->tot_len; std::size_t count=0;
		for(auto* q=p;q;q=q->next){ if(!q->payload || !q->len || q->len>total-count || q->tot_len!=total-count){ fail(); return ERR_VAL; } count+=q->len; }
		if(count!=total){ fail(); return ERR_VAL; }
		if(total>Capacity-used_){ return ERR_MEM; }
		for(auto* q=p;q;q=q->next){
			const auto* bytes=static_cast<const std::uint8_t*>(q->payload);
			for(std::size_t i=0;i<q->len;++i){ data_[(head_+used_)%Capacity]=bytes[i]; ++used_; }
		}
		return ERR_OK;
	}
	bool acknowledge(std::size_t size){ if(!live() || !size || size>unacked_){ fail(); return false; } unacked_-=size; return true; }
	// TCPのコピー済み暗号文だけを受理する。送信完了は別途ACKで確認する。
	static int send(void* context,const unsigned char* data,std::size_t size){
		if(!context){ return Failure; } auto& self=*static_cast<ManagerLwipTlsBio*>(context);
		if(!self.live() || !data || !size){ return self.fail(); }
		const auto available=static_cast<std::size_t>(tcp_sndbuf(self.pcb_)); if(size>available){ size=available; } if(size>INT_MAX){ size=INT_MAX; }
		if(!size){ return WantWrite; }
		if(size>SIZE_MAX-self.unacked_){ return self.fail(); }
		const auto result=tcp_write(self.pcb_,data,static_cast<u16_t>(size),TCP_WRITE_FLAG_COPY);
		if(result==ERR_MEM){ return WantWrite; } if(result!=ERR_OK){ return self.fail(); }
		self.unacked_+=size; return static_cast<int>(size);
	}
	static int recv(void* context,unsigned char* data,std::size_t size){
		if(!context){ return Failure; } auto& self=*static_cast<ManagerLwipTlsBio*>(context);
		if(!self.live() || !data || !size){ return self.fail(); }
		if(size>self.used_){ size=self.used_; } if(size>INT_MAX){ size=INT_MAX; }
		if(!size){ return WantRead; }
		for(std::size_t i=0;i<size;++i){ data[i]=self.data_[self.head_]; self.data_[self.head_]=0; self.head_=(self.head_+1)%Capacity; }
		self.used_-=size; tcp_recved(self.pcb_,static_cast<u16_t>(size)); return static_cast<int>(size);
	}
};
}

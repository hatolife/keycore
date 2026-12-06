#pragma once
#include <keycore/manager_http_channel.hpp>
#include <keycore/manager_http_response.hpp>
namespace keycore {
// 0025の通信枠。0024が信頼済みのUI/API/送信許可を注入し、機能別の権限判定を行う。
// 単一実行文脈で使用し、コールバックは再入しない。受信チャネルは本オブジェクトより長寿命とする。
template<std::size_t ReceiveCapacity=5120,std::size_t ResponseCapacity=5120> class ManagerHttpExchange {
	static_assert(ResponseCapacity>=1024 && ResponseCapacity<=ManagerHttpResponse::MaxHeader+ManagerHttpResponse::MaxBody,"invalid HTTP response capacity");
	ManagerHttpChannel<ReceiveCapacity>& channel_;
	char bytes_[ResponseCapacity]{};
	std::size_t written_=0;
	ManagerHttpView tail_{};
	// 静的GET配信を選んだ場合だけ、寿命が固定されたFlash領域を借用する。
	template<class Render> static auto renderGet(Render& render,const ManagerHttpRequest& r,const ManagerHttpPeer& p,const char* csrf,char* out,std::size_t cap,std::size_t& n,ManagerHttpView& tail,int)->decltype(render(r,p,csrf,out,cap,n,&tail)){ return render(r,p,csrf,out,cap,n,&tail); }
	template<class Render> static bool renderGet(Render& render,const ManagerHttpRequest& r,const ManagerHttpPeer& p,const char* csrf,char* out,std::size_t cap,std::size_t& n,ManagerHttpView&,long){ return render(r,p,csrf,out,cap,n); }
	std::uint64_t connection_=0;
	ManagerHttpPeer peer_{};
	void wipe(){ volatile char* p=bytes_; for(std::size_t i=0;i<sizeof(bytes_);++i){ p[i]=0; } }
	void clear(){ wipe(); written_=0; tail_={}; connection_=0; peer_={}; }
	void abort(){ if(connection_){ channel_.connectionClosed(connection_); } clear(); }
public:
	explicit ManagerHttpExchange(ManagerHttpChannel<ReceiveCapacity>& channel):channel_(channel){}
	ManagerHttpExchange(const ManagerHttpExchange&)=delete;
	ManagerHttpExchange& operator=(const ManagerHttpExchange&)=delete;
	~ManagerHttpExchange(){ abort(); }
	bool usesAccess(const ManagerAccess& access) const{ return channel_.usesAccess(access); }
	void poll(std::uint32_t now){
		if(connection_){ if(!channel_.responseValid(connection_,now)){ clear(); } }
		else{ channel_.poll(now); }
	}
	bool connectionValid(std::uint64_t connection,std::uint32_t now){ poll(now); return channel_.connectionValid(connection,now); }
	bool begin(std::uint64_t connection,ManagerTransport transport,bool usbManagement,std::uint32_t now){ poll(now); return !connection_ && channel_.begin(connection,transport,usbManagement,now); }
	ManagerHttpResult append(std::uint64_t connection,std::uint32_t now,const char* data,std::size_t size){
		poll(now); const auto result=channel_.append(connection,now,data,size); poll(now); return result;
	}
	// 完全な要求を一度だけ処理する。APIは最大出力容量を確認してから副作用を開始し、操作自身の失効確認を行う。
	// renderはGETの完全応答、apiはPOSTの本文と固定ステータスを返す。未知経路は呼出し側でNotFoundとする。
	template<class Clock,class Rng,class Render,class Api> bool prepare(std::uint64_t connection,Clock clock,Rng rng,Render render,Api api){
		using S=ManagerHttpStatus;
		const auto now=clock(); poll(now);
		if(connection_){ return false; }
		ManagerHttpRequest request; const char* csrf=nullptr;
		if(!channel_.take(connection,now,rng,request,peer_,csrf)){ return false; }
		connection_=connection;
		if(!request.post){
			const bool rendered=renderGet(render,request,peer_,csrf,bytes_,sizeof(bytes_),written_,tail_,0);
			if(!channel_.releaseRequest(connection) || !rendered || !written_ || written_>sizeof(bytes_) || tail_.size>ManagerHttpResponse::MaxStaticBody || (tail_.size && !tail_.data)){ abort(); return false; }
		}else{
			constexpr std::size_t offset=ManagerHttpResponse::MaxHeader, capacity=ResponseCapacity-offset;
			std::size_t body=0, header=0;
			auto status=api(request,peer_,now,reinterpret_cast<std::uint8_t*>(bytes_+offset),capacity,body);
			if(!channel_.releaseRequest(connection)){ abort(); return false; }
			if(status!=S::Ok || body>capacity){ wipe(); body=0; if(status==S::Ok){ status=S::Failed; } }
			if(!ManagerHttpResponse::header(status,body,nullptr,bytes_,offset,header)){
				wipe(); body=0; if(!ManagerHttpResponse::header(S::Failed,0,nullptr,bytes_,offset,header)){ abort(); return false; }
			}
			std::memmove(bytes_+header,bytes_+offset,body); written_=header+body;
			volatile char* p=bytes_; for(std::size_t i=written_;i<sizeof(bytes_);++i){ p[i]=0; }
		}
		if(!channel_.responseValid(connection,clock())){ clear(); return false; }
		return true;
	}
	// 送信の直前に毎回呼ぶ。permitは0024の操作別認証・秘密寿命等の検査で、受信許可の代替ではない。
	// viewは即時送信用の借用であり、別実行文脈や送信キューへ保持しない。
	template<class Permit> bool view(std::uint64_t connection,std::uint32_t now,Permit permit,ManagerHttpView& out){
		out={}; poll(now);
		if(!connection || connection!=connection_ || !written_){ return false; }
		if(!permit(peer_) || !channel_.responseValid(connection,now)){ abort(); return false; }
		if(tail_.size){ return false; }
		out={bytes_,written_}; return true;
	}
	// オフセットに対応する連続領域だけを借用する。送信終了位置でも許可を再検査する。
	template<class Permit> bool viewAt(std::uint64_t connection,std::uint32_t now,Permit permit,std::size_t offset,ManagerHttpView& out,std::size_t& total){
		out={}; total=0; poll(now);
		if(!connection || connection!=connection_ || !written_){ return false; }
		if(!permit(peer_) || !channel_.responseValid(connection,now)){ abort(); return false; }
		total=written_+tail_.size;
		if(offset>total){ return false; }
		if(offset<written_){ out={bytes_+offset,written_-offset}; }
		else if(offset<total){ out={tail_.data+offset-written_,total-offset}; }
		return true;
	}
	bool finish(std::uint64_t connection,std::uint32_t now,bool delivered){
		poll(now); if(!connection || connection!=connection_){ return false; }
		const bool done=channel_.finish(connection,delivered); clear(); return done;
	}
	void connectionClosed(std::uint64_t connection){ channel_.connectionClosed(connection); if(connection && connection==connection_){ clear(); } }
	void close(){ channel_.close(); clear(); }
};
}

#pragma once
#include <keycore/manager_http.hpp>
#include <keycore/manager_http_response.hpp>
#include <keycore/manager_passkeys.hpp>
namespace keycore {
// ManagerHttpSlotで検査された要求専用。peerはUSB/TLS接続管理層で生成する。
// PIN/UV・cm権限の取得と認証試行の照合は信頼済み認証層へ接続するまで公開しない。
template<class Backend> class ManagerHttpPasskeys {
	using R=ManagerPasskeyResult;
	ManagerPasskeys<Backend>& service_;
	static std::uint64_t read64(const char* p){ std::uint64_t v=0; for(unsigned i=0;i<8;++i){ v|=std::uint64_t(static_cast<unsigned char>(p[i]))<<(8*i); } return v; }
	static std::uint32_t read32(const char* p){ return static_cast<std::uint32_t>(read64Part(p,4)); }
	static std::uint64_t read64Part(const char* p,unsigned n){ std::uint64_t v=0; for(unsigned i=0;i<n;++i){ v|=std::uint64_t(static_cast<unsigned char>(p[i]))<<(8*i); } return v; }
	static void write(std::uint8_t* p,std::uint64_t v,unsigned n){ for(unsigned i=0;i<n;++i){ p[i]=static_cast<std::uint8_t>(v>>(8*i)); } }
	static void text(std::uint8_t* p,std::size_t& at,const ManagerPasskeyText& t){ write(p+at,t.size,2); at+=2; std::memcpy(p+at,t.data,t.size); at+=t.size; }
	static void wipe(ManagerPasskeyDisplay& d){ auto* p=reinterpret_cast<volatile unsigned char*>(&d); for(std::size_t i=0;i<sizeof(d);++i){ p[i]=0; } }
public:
	// 0025の共通応答へ変換する。結果不明は成功にせず、UIは自動再送しない。
	static ManagerHttpStatus status(R result){
		switch(result){
			case R::Ok: return ManagerHttpStatus::Ok;
			case R::Denied: return ManagerHttpStatus::Denied;
			case R::Busy: case R::Unavailable: return ManagerHttpStatus::Busy;
			case R::Invalid: return ManagerHttpStatus::Invalid;
			case R::Conflict: return ManagerHttpStatus::Conflict;
			case R::Unsupported: return ManagerHttpStatus::NotFound;
			case R::Unknown: return ManagerHttpStatus::Failed;
		}
		return ManagerHttpStatus::Failed;
	}
	static constexpr std::size_t CatalogSize=16, MaxRowSize=4*(2+256);
	explicit ManagerHttpPasskeys(ManagerPasskeys<Backend>& service):service_(service){}
	R handle(const ManagerHttpRequest& req,const ManagerPasskeyPeer& peer,std::uint32_t now,std::uint8_t* output,std::size_t capacity,std::size_t& written){
		written=0;
		if(!req.post){ return R::Unsupported; }
		if(req.body.size && !req.body.data){ return R::Invalid; }
		const auto* p=req.body.data;
		if(req.path.equals("/api/v1/passkeys-open")){
			if(req.body.size || !output || capacity<CatalogSize){ return R::Invalid; }
			ManagerPasskeyCatalog catalog{};
			const auto r=service_.open(peer,now,catalog); if(r!=R::Ok){ return r; }
			write(output,catalog.view,8); write(output+8,catalog.existing,4); write(output+12,catalog.remaining,4); written=CatalogSize; return R::Ok;
		}
		if(req.path.equals("/api/v1/passkeys-read")){
			if(req.body.size!=12 || !output || capacity<MaxRowSize){ return R::Invalid; }
			ManagerPasskeyDisplay display{};
			const auto r=service_.read(peer,read64(p),read32(p+8),now,display);
			if(r==R::Ok){ text(output,written,display.rp); text(output,written,display.service); text(output,written,display.account); text(output,written,display.name); }
			wipe(display); return r;
		}
		if(req.path.equals("/api/v1/passkeys-delete-prepare")){
			if(req.body.size!=13 || static_cast<unsigned char>(p[12])!=1 || !output || capacity<8){ return R::Invalid; }
			std::uint64_t target=0; const auto r=service_.prepare(peer,read64(p),read32(p+8),true,now,target);
			if(r==R::Ok){ write(output,target,8); written=8; } return r;
		}
		if(req.path.equals("/api/v1/passkeys-delete-auth-begin")){
			if(req.body.size!=8 || !output || capacity<4){ return R::Invalid; }
			const auto attempt=service_.beginReauth(peer,read64(p),now); if(!attempt){ return R::Denied; }
			write(output,attempt,4); written=4; return R::Ok;
		}
		const bool commit=req.path.equals("/api/v1/passkeys-delete-commit"), cancel=req.path.equals("/api/v1/passkeys-delete-cancel");
		if(!commit && !cancel){ return R::Unsupported; }
		if(req.body.size!=8){ return R::Invalid; }
		if(cancel){ return service_.cancel(peer,read64(p),now); }
		return service_.commit(peer,read64(p),now);
	}
};
}

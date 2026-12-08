#pragma once
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <cstring>
namespace keycore {
enum class ManagerHttpStatus : std::uint16_t { Ok=200, Invalid=400, Denied=403, NotFound=404, Conflict=409, TooLarge=413, Failed=500, Busy=503 };
// 信頼済みサービスの結果だけを固定HTTPヘッダーへ変換する。要求本文や診断文字列を反映しない。
class ManagerHttpResponse {
	static const char* statusLine(ManagerHttpStatus status){
		switch(status){
			case ManagerHttpStatus::Ok: return "200 OK";
			case ManagerHttpStatus::Invalid: return "400 Bad Request";
			case ManagerHttpStatus::Denied: return "403 Forbidden";
			case ManagerHttpStatus::NotFound: return "404 Not Found";
			case ManagerHttpStatus::Conflict: return "409 Conflict";
			case ManagerHttpStatus::TooLarge: return "413 Payload Too Large";
			case ManagerHttpStatus::Failed: return "500 Internal Server Error";
			case ManagerHttpStatus::Busy: return "503 Service Unavailable";
		}
		return nullptr;
	}
	static bool validHash(const char* hash){
		if(!hash || std::strlen(hash)!=44 || hash[43]!='='){ return false; }
		for(std::size_t i=0;i<43;++i){ const char c=hash[i]; if(!((c>='A' && c<='Z') || (c>='a' && c<='z') || (c>='0' && c<='9') || c=='+' || c=='/')){ return false; } }
		return true;
	}
public:
	static constexpr std::size_t MaxHeader=512, MaxBody=16384, MaxStaticBody=256*1024;
	// HTMLは信頼済みの静的スクリプトと任意のスタイルハッシュのみを許可する。失敗時は出力を変更しない。
	static bool header(ManagerHttpStatus status,std::size_t bodySize,const char* scriptHash,char* output,std::size_t capacity,std::size_t& written,const char* styleHash=nullptr){
		written=0;
		const auto* line=statusLine(status);
		if(!line || !output || bodySize>(scriptHash?MaxStaticBody:MaxBody) || (status!=ManagerHttpStatus::Ok && (bodySize || scriptHash)) || (scriptHash && !validHash(scriptHash)) || (styleHash && (!scriptHash || !validHash(styleHash)))){ return false; }
		char temp[MaxHeader]; int n=0;
		if(scriptHash){
			// 同一オリジンPOSTのOriginがnullにならないようにする。外部へのRefererは送らない。
			n=std::snprintf(temp,sizeof(temp),"HTTP/1.1 %s\r\nContent-Type: text/html; charset=utf-8\r\nContent-Length: %zu\r\nCache-Control: no-store\r\nX-Content-Type-Options: nosniff\r\nX-Frame-Options: DENY\r\nReferrer-Policy: same-origin\r\nContent-Security-Policy: default-src 'none'; script-src 'sha256-%s'; %s%s%sconnect-src 'self'; base-uri 'none'; form-action 'none'; frame-ancestors 'none'\r\nConnection: close\r\n\r\n",line,bodySize,scriptHash,styleHash?"style-src 'sha256-":"",styleHash?styleHash:"",styleHash?"'; ":"");
		}else{
			n=std::snprintf(temp,sizeof(temp),"HTTP/1.1 %s\r\nContent-Type: application/octet-stream\r\nContent-Length: %zu\r\nCache-Control: no-store\r\nX-Content-Type-Options: nosniff\r\nX-Frame-Options: DENY\r\nReferrer-Policy: no-referrer\r\nContent-Security-Policy: default-src 'none'; frame-ancestors 'none'; sandbox\r\nConnection: close\r\n\r\n",line,bodySize);
		}
		if(n<0 || static_cast<std::size_t>(n)>=sizeof(temp) || static_cast<std::size_t>(n)>capacity){ return false; }
		written=static_cast<std::size_t>(n); std::memcpy(output,temp,written); return true;
	}
};
}

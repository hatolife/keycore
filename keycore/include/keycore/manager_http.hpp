#pragma once
#include <cstddef>
#include <cstdint>
#include <cstring>
namespace keycore {
struct ManagerHttpView {
	const char* data=nullptr;
	std::size_t size=0;
	bool equals(const char* s) const{ return s && size==std::strlen(s) && (!size || (data && std::memcmp(data,s,size)==0)); }
};
struct ManagerHttpPolicy {
	const char* host;
	const char* origin;
	const char* csrf;
	std::size_t maxBody;
	bool historyPage=false;
};
enum class ManagerHttpResult : std::uint8_t { Ok, Invalid, TooLarge, Forbidden, Incomplete };
struct ManagerHttpRequest {
	bool post=false;
	ManagerHttpView path{},body{};
};
// 単一の完全なHTTP/1.1要求のみを受け付ける。TLS・USB境界・受信期限は上位層で強制する。
class ManagerHttp {
	static constexpr std::size_t MaxHeader=4096, MaxLine=1024, MaxBody=16384;
	static char lower(char c){ if(c>='A' && c<='Z'){ return char(c-'A'+'a'); } return c; }
	static bool name(ManagerHttpView v,const char* s){
		if(v.size!=std::strlen(s)){ return false; }
		for(std::size_t i=0;i<v.size;++i){ if(lower(v.data[i])!=s[i]){ return false; } }
		return true;
	}
	static bool token(ManagerHttpView v){
		if(!v.size){ return false; }
		for(std::size_t i=0;i<v.size;++i){ const char c=lower(v.data[i]); if(!((c>='a' && c<='z') || (c>='0' && c<='9') || c=='-')){ return false; } }
		return true;
	}
	static bool ascii(ManagerHttpView v){ for(std::size_t i=0;i<v.size;++i){ const auto c=static_cast<unsigned char>(v.data[i]); if(c<32 || c>126){ return false; } } return true; }
	static ManagerHttpResult line(const char* p,std::size_t n,std::size_t& at,ManagerHttpView& v){
		using R=ManagerHttpResult;
		const auto start=at;
		while(at<n && at<MaxHeader && at-start<=MaxLine){
			if(p[at]=='\r'){
				if(at+1>=MaxHeader){ return R::TooLarge; }
				if(at+1>=n){ return R::Incomplete; }
				if(p[at+1]!='\n'){ return R::Invalid; }
				v={p+start,at-start}; at+=2; if(!ascii(v)){ return R::Invalid; } return R::Ok;
			}
			if(p[at]=='\n'){ return R::Invalid; }
			++at;
		}
		if(at>=MaxHeader || at-start>MaxLine){ return R::TooLarge; }
		return R::Incomplete;
	}
	static bool decimal(ManagerHttpView v,std::size_t& out){
		if(!v.size || v.size>5 || (v.size>1 && v.data[0]=='0')){ return false; }
		out=0;
		for(std::size_t i=0;i<v.size;++i){ const auto c=v.data[i]; if(c<'0' || c>'9'){ return false; } out=out*10+std::size_t(c-'0'); }
		return true;
	}
	static bool csrf(ManagerHttpView v,const char* expected){
		if(!expected || std::strlen(expected)!=32 || v.size!=32){ return false; }
		unsigned diff=0;
		for(std::size_t i=0;i<32;++i){ const char c=expected[i]; if(!((c>='0' && c<='9') || (c>='a' && c<='f'))){ return false; } diff|=static_cast<unsigned char>(v.data[i]^c); }
		return diff==0;
	}
public:
	static ManagerHttpResult inspect(const char* p,std::size_t n,const ManagerHttpPolicy& policy,ManagerHttpRequest& out,std::size_t* expected=nullptr){
		using R=ManagerHttpResult;
		out={}; if(expected){ *expected=0; }
		if(!p || !policy.host || !*policy.host || !policy.origin || !*policy.origin || policy.maxBody>MaxBody){ return R::Invalid; }
		if(n>MaxHeader+policy.maxBody){ return R::TooLarge; }
		std::size_t at=0; ManagerHttpView v{};
		const auto first=line(p,n,at,v); if(first!=R::Ok){ return first; }
		std::size_t prefix=0; bool post=false;
		if(v.size>=4 && std::memcmp(v.data,"GET ",4)==0){ prefix=4; }
		else if(v.size>=5 && std::memcmp(v.data,"POST ",5)==0){ prefix=5; post=true; }
		else{ return R::Invalid; }
		if(v.size<=prefix+9 || std::memcmp(v.data+v.size-9," HTTP/1.1",9)!=0){ return R::Invalid; }
		const ManagerHttpView path{v.data+prefix,v.size-prefix-9};
		if(path.data[0]!='/' || path.size>128){ return R::Invalid; }
		for(std::size_t i=0;i<path.size;++i){ const auto c=path.data[i]; if(!((c>='a' && c<='z') || (c>='0' && c<='9') || c=='/' || c=='-')){ return R::Invalid; } }
		if(!post && !path.equals("/") && !(policy.historyPage && path.equals("/history"))){ return R::Forbidden; }
		if(post && (path.size<=8 || std::memcmp(path.data,"/api/v1/",8)!=0)){ return R::Forbidden; }
		unsigned seen=0; std::size_t length=0; unsigned headers=0;
		for(;;){
			const auto next=line(p,n,at,v); if(next!=R::Ok){ return next; }
			if(!v.size){ break; }
			if(++headers>32){ return R::TooLarge; }
			std::size_t colon=0; while(colon<v.size && v.data[colon]!=':'){ ++colon; }
			if(colon==v.size || !token({v.data,colon})){ return R::Invalid; }
			const ManagerHttpView key{v.data,colon};
			std::size_t begin=colon+1,end=v.size; while(begin<end && v.data[begin]==' '){ ++begin; } while(end>begin && v.data[end-1]==' '){ --end; }
			const ManagerHttpView value{v.data+begin,end-begin};
			unsigned bit=0;
			if(name(key,"host")){ bit=1; if(!value.equals(policy.host)){ return R::Forbidden; } }
			else if(name(key,"origin")){ bit=2; if(!value.equals(policy.origin)){ return R::Forbidden; } }
			else if(name(key,"content-length")){ bit=4; if(!decimal(value,length)){ return R::Invalid; } if(length>policy.maxBody){ return R::TooLarge; } }
			else if(name(key,"content-type")){ bit=8; if(!value.equals("application/octet-stream")){ return R::Invalid; } }
			else if(name(key,"x-keycore-csrf")){ bit=16; if(!csrf(value,policy.csrf)){ return R::Forbidden; } }
			else if(name(key,"transfer-encoding") || name(key,"upgrade") || name(key,"expect") || name(key,"content-encoding") || name(key,"trailer")){ return R::Invalid; }
			if(seen&bit){ return R::Invalid; }
			seen|=bit;
		}
		if(!(seen&1)){ return R::Forbidden; }
		if(post && (seen&31)!=31){ return R::Forbidden; }
		if(!post && ((seen&24) || length)){ return R::Invalid; }
		if(expected){ *expected=at+length; }
		if(n-at<length){ return R::Incomplete; }
		if(n-at>length){ return R::Invalid; }
		out={post,path,{p+at,length}}; return R::Ok;
	}
	// 完全なフレームを要求する既存呼出しでは途中入力も不正扱いにする。
	static ManagerHttpResult parse(const char* p,std::size_t n,const ManagerHttpPolicy& policy,ManagerHttpRequest& out){
		const auto result=inspect(p,n,policy,out);
		if(result==ManagerHttpResult::Incomplete){ return ManagerHttpResult::Invalid; }
		return result;
	}
};
}

#include <keycore/manager_http_response.hpp>
#include <array>
#include <cstdlib>
#include <cstdio>
#include <iostream>
#include <string>
using namespace keycore;
#define CHECK(x) do { if(!(x)){ std::cerr<<__LINE__<<": "<<#x<<'\n'; std::exit(1); } }while(false)
using S=ManagerHttpStatus;
// 組み込みのバイナリヘッダーを従来の書式と全長の境界で照合する。
void testBinary(){
	const S statuses[]={S::Ok,S::Invalid,S::Denied,S::NotFound,S::Conflict,S::TooLarge,S::Failed,S::Busy};
	const char* lines[]={"200 OK","400 Bad Request","403 Forbidden","404 Not Found","409 Conflict",
		"413 Payload Too Large","500 Internal Server Error","503 Service Unavailable"};
	std::array<char,ManagerHttpResponse::MaxHeader> out{};
	char temp[ManagerHttpResponse::MaxHeader];
	for(unsigned i=0;i<8;++i){
		const auto* line=lines[i];
		for(std::size_t bodySize=0;bodySize<=(i?0:ManagerHttpResponse::MaxBody);++bodySize){
			const int n=std::snprintf(temp,sizeof(temp),"HTTP/1.1 %s\r\nContent-Type: application/octet-stream\r\nContent-Length: %zu\r\nCache-Control: no-store\r\nX-Content-Type-Options: nosniff\r\nX-Frame-Options: DENY\r\nReferrer-Policy: no-referrer\r\nContent-Security-Policy: default-src 'none'; frame-ancestors 'none'; sandbox\r\nConnection: close\r\n\r\n",line,bodySize);
			CHECK(n>0 && static_cast<std::size_t>(n)<out.size());
			const auto len=static_cast<std::size_t>(n);
			std::size_t written=1;
			out.fill('x');
			CHECK(!ManagerHttpResponse::binary(statuses[i],bodySize,out.data(),len-1,written) && !written);
			for(auto c:out){ CHECK(c=='x'); }
			CHECK(ManagerHttpResponse::binary(statuses[i],bodySize,out.data(),len,written));
			CHECK(written==len && !std::memcmp(out.data(),temp,len) && out[len]=='x');
			out.fill('x');
			CHECK(ManagerHttpResponse::header(statuses[i],bodySize,nullptr,out.data(),len,written));
			CHECK(written==len && !std::memcmp(out.data(),temp,len) && out[len]=='x');
		}
	}
}
void testHeader(){
	std::array<char,ManagerHttpResponse::MaxHeader> out{}; std::size_t n=0;
	const auto make=[&](S s,std::size_t len,const char* hash=nullptr){ return ManagerHttpResponse::header(s,len,hash,out.data(),out.size(),n); };
	const S statuses[]={S::Ok,S::Invalid,S::Denied,S::NotFound,S::Conflict,S::TooLarge,S::Failed,S::Busy};
	for(const auto status:statuses){
		CHECK(make(status,0)); const std::string h(out.data(),n);
		CHECK(h.find("HTTP/1.1 "+std::to_string(static_cast<unsigned>(status))+" ")==0);
		CHECK(h.find("Content-Length: 0\r\n")!=std::string::npos && h.find("Content-Type: application/octet-stream\r\n")!=std::string::npos);
		CHECK(h.find("Cache-Control: no-store\r\n")!=std::string::npos && h.find("X-Content-Type-Options: nosniff\r\n")!=std::string::npos && h.find("X-Frame-Options: DENY\r\n")!=std::string::npos && h.find("Referrer-Policy: no-referrer\r\n")!=std::string::npos);
		CHECK(h.find("default-src 'none'; frame-ancestors 'none'; sandbox")!=std::string::npos && h.find("Connection: close\r\n\r\n")==n-21);
		CHECK(h.find("Access-Control-Allow")==std::string::npos && h.find("Location:")==std::string::npos && h.find("Set-Cookie:")==std::string::npos);
		if(status!=S::Ok){ CHECK(!make(status,1) && n==0); }
	}
	CHECK(make(S::Ok,16384)); const std::string h(out.data(),n); CHECK(h.find("Content-Length: 16384\r\n")!=std::string::npos);
	const auto size=n; out.fill('x'); CHECK(!ManagerHttpResponse::header(S::Ok,16384,nullptr,out.data(),size-1,n) && n==0); for(auto c:out){ CHECK(c=='x'); }
	CHECK(ManagerHttpResponse::header(S::Ok,16384,nullptr,out.data(),size,n) && n==size && out[size]=='x');
	CHECK(!make(S::Ok,16385) && !make(S::Ok,SIZE_MAX) && !make(static_cast<S>(201),0) && n==0);
	CHECK(!ManagerHttpResponse::header(S::Ok,0,nullptr,nullptr,0,n) && n==0);
}
void testHtml(){
	std::array<char,512> out{}; std::size_t n=0;
	const char hash[]="21bCfIUz2MPe48ma8QYNSv6bEx7k55JnetxsLbk9AKU=";
	CHECK(ManagerHttpResponse::header(S::Ok,123,hash,out.data(),out.size(),n));
	const std::string h(out.data(),n); CHECK(h.find("text/html; charset=utf-8\r\n")!=std::string::npos && h.find(std::string("script-src 'sha256-")+hash+"'")!=std::string::npos);
	CHECK(h.find("connect-src 'self'; base-uri 'none'; form-action 'none'; frame-ancestors 'none'")!=std::string::npos);
	CHECK(h.find("Referrer-Policy: same-origin\r\n")!=std::string::npos && h.find("Referrer-Policy: no-referrer\r\n")==std::string::npos);
	std::string bad=hash; for(std::size_t i=0;i<bad.size();++i){ bad=hash; bad[i]='\n'; CHECK(!ManagerHttpResponse::header(S::Ok,123,bad.c_str(),out.data(),out.size(),n) && n==0); }
	CHECK(!ManagerHttpResponse::header(S::Ok,123,"abc",out.data(),out.size(),n));
	CHECK(!ManagerHttpResponse::header(S::Denied,0,hash,out.data(),out.size(),n));
	CHECK(ManagerHttpResponse::header(S::Ok,32768,hash,out.data(),out.size(),n));
	CHECK(ManagerHttpResponse::header(S::Ok,ManagerHttpResponse::MaxStaticBody,hash,out.data(),out.size(),n));
	CHECK(!ManagerHttpResponse::header(S::Ok,ManagerHttpResponse::MaxStaticBody+1,hash,out.data(),out.size(),n));
	CHECK(!ManagerHttpResponse::header(S::Ok,32768,nullptr,out.data(),out.size(),n));
	CHECK(h.find("style-src")==std::string::npos);
	CHECK(ManagerHttpResponse::header(S::Ok,ManagerHttpResponse::MaxStaticBody,hash,out.data(),out.size(),n,hash));
	const std::string styled(out.data(),n); CHECK(styled.find(std::string("style-src 'sha256-")+hash+"'; connect-src 'self'")!=std::string::npos && styled.find("unsafe-inline")==std::string::npos);
	const auto size=n; out.fill('x'); CHECK(!ManagerHttpResponse::header(S::Ok,ManagerHttpResponse::MaxStaticBody,hash,out.data(),size-1,n,hash) && n==0); for(auto c:out){ CHECK(c=='x'); }
	CHECK(!ManagerHttpResponse::header(S::Ok,123,nullptr,out.data(),out.size(),n,hash) && n==0);
	CHECK(!ManagerHttpResponse::header(S::Denied,0,hash,out.data(),out.size(),n,hash) && n==0);
	for(std::size_t i=0;i<bad.size();++i){ bad=hash; bad[i]='\n'; CHECK(!ManagerHttpResponse::header(S::Ok,123,hash,out.data(),out.size(),n,bad.c_str()) && n==0); }
	for(auto c:out){ CHECK(c=='x'); }
}
int main(){ testBinary(); testHeader(); testHtml(); std::cout<<"manager HTTP response tests PASS\n"; }

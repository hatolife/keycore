#include <keycore/manager_http.hpp>
#include <cstdlib>
#include <iostream>
#include <string>
using namespace keycore;
#define CHECK(x) do { if(!(x)){ std::cerr<<__LINE__<<": "<<#x<<'\n'; std::exit(1); } }while(false)
using R=ManagerHttpResult;
void testHttp(){
	const ManagerHttpPolicy policy{"keycore.local","http://keycore.local","0123456789abcdef0123456789abcdef",1024};
	ManagerHttpRequest out;
	auto parse=[&](const std::string& s){ return ManagerHttp::parse(s.data(),s.size(),policy,out); };
	const std::string get="GET / HTTP/1.1\r\nHost: keycore.local\r\n\r\n";
	const std::string post="POST /api/v1/apply HTTP/1.1\r\nHost: keycore.local\r\nOrigin: http://keycore.local\r\nContent-Length: 3\r\nContent-Type: application/octet-stream\r\nX-KeyCore-CSRF: 0123456789abcdef0123456789abcdef\r\n\r\nabc";
	CHECK(parse(get)==R::Ok && !out.post && out.path.equals("/") && !out.body.size);
	CHECK(parse(post)==R::Ok && out.post && out.path.equals("/api/v1/apply") && out.body.equals("abc"));
	auto change=[&](const std::string& from,const std::string& to){ auto s=post; const auto i=s.find(from); CHECK(i!=std::string::npos); s.replace(i,from.size(),to); return parse(s); };
	CHECK(change("Host: keycore.local","Host: evil.local")==R::Forbidden);
	CHECK(change("Origin: http://keycore.local\r\n","")==R::Forbidden);
	CHECK(change("Origin: http://keycore.local","Origin: null")==R::Forbidden);
	CHECK(change("http://keycore.local","https://keycore.local")==R::Forbidden);
	CHECK(change("0123456789abcdef0123456789abcdef","0123456789abcdef0123456789abcdee")==R::Forbidden);
	CHECK(change("X-KeyCore-CSRF: 0123456789abcdef0123456789abcdef\r\n","")==R::Forbidden);
	CHECK(change("Content-Length: 3","Content-Length: 3\r\ncontent-length: 3")==R::Invalid);
	CHECK(change("Content-Length: 3","Content-Length: 03")==R::Invalid);
	CHECK(change("Content-Length: 3","Content-Length: 1025")==R::TooLarge);
	CHECK(change("Content-Length: 3","Content-Length: 2")==R::Invalid);
	CHECK(change("Content-Length: 3","Content-Length: 4")==R::Invalid);
	CHECK(change("Host: keycore.local","Host: keycore.local\r\nHOST: keycore.local")==R::Invalid);
	CHECK(change("Host: keycore.local","Host: keycore.local\r\nTransfer-Encoding: chunked")==R::Invalid);
	CHECK(change("Host: keycore.local","Host : keycore.local")==R::Invalid);
	CHECK(change("Host: keycore.local","Host: keycore.local\r\n folded")==R::Invalid);
	CHECK(change("/api/v1/apply","/api/v1/%61pply")==R::Invalid);
	CHECK(change("/api/v1/apply","/api/v1/apply?x=1")==R::Invalid);
	CHECK(change("/api/v1/apply","http://keycore.local/api/v1/apply")==R::Invalid);
	CHECK(parse("GET /api/v1/apply HTTP/1.1\r\nHost: keycore.local\r\n\r\n")==R::Forbidden);
	CHECK(parse(get+get)==R::Invalid);
	CHECK(parse(post+get)==R::Invalid);
	CHECK(parse(std::string(6000,'x'))==R::TooLarge);
	for(std::size_t n=0;n<post.size();++n){ CHECK(ManagerHttp::parse(post.data(),n,policy,out)!=R::Ok && !out.path.data); }
	for(std::size_t i=0;i<post.size()-3;++i){ auto s=post; s[i]='\0'; CHECK(parse(s)!=R::Ok && !out.path.data); }
	std::uint32_t seed=1;
	for(unsigned i=0;i<10000;++i){ auto s=post; seed=seed*1664525u+1013904223u; s[seed%s.size()]=static_cast<char>(seed>>24); const auto result=parse(s); if(result==R::Ok){ CHECK(out.post && out.body.size==3); } }
}
int main(){ testHttp(); std::cout<<"manager HTTP tests PASS\n"; }

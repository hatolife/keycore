#include <keycore/manager_http_ui.hpp>
#include <array>
#include <cstdlib>
#include <iostream>
#include <string>
using namespace keycore;
#define CHECK(x) do { if(!(x)){ std::cerr<<__LINE__<<": "<<#x<<'\n'; std::exit(1); } }while(false)
using R=ManagerUiResult; using M=ManagerMode; using T=ManagerTransport;
static constexpr char token[]="0123456789abcdef0123456789abcdef";
void testUi(bool emit){
	const ManagerHttpPolicy policy{"keycore.local","http://keycore.local",token,1024};
	const std::string get="GET / HTTP/1.1\r\nHost: keycore.local\r\n\r\n";
	ManagerHttpRequest request;
	CHECK(ManagerHttp::parse(get.data(),get.size(),policy,request)==ManagerHttpResult::Ok);
	ManagerAccess access({true,true,true}); std::array<char,4096> out{}; std::size_t n=0;
	auto call=[&](T transport=T::Http,bool usb=true,std::uint64_t channel=1,const char* csrf=token,std::size_t capacity=4096){ return ManagerHttpUi::render(request,access,transport,usb,channel,access.generation(),csrf,out.data(),capacity,n); };
	CHECK(call()==R::Denied && n==0); CHECK(access.select(M::Basic,true)); CHECK(call()==R::Ok);
	const std::string response(out.data(),n); const auto split=response.find("\r\n\r\n"); CHECK(split!=std::string::npos);
	const auto body=response.substr(split+4);
	CHECK(response.find("Content-Length: "+std::to_string(body.size())+"\r\n")!=std::string::npos);
	CHECK(response.find("Cache-Control: no-store\r\n")!=std::string::npos && response.find("frame-ancestors 'none'")!=std::string::npos);
	CHECK(response.find("Content-Type: text/html; charset=utf-8\r\n")!=std::string::npos && body.find(token)!=std::string::npos);
	CHECK(body.find("/api/v1/keymap")!=std::string::npos && body.find("/api/v1/apply")==std::string::npos && body.find("/api/v1/save")==std::string::npos);
	const auto size=n; CHECK(call(T::Http,true,1,token,size)==R::Ok && n==size);
	out.fill('x'); CHECK(call(T::Http,true,1,token,size-1)==R::TooSmall && n==0 && out.front()=='x' && out.back()=='x');
	CHECK(call(T::Http,true,1,"abc")==R::Invalid && n==0); CHECK(call(T::Http,true,1,nullptr)==R::Invalid);
	CHECK(call(T::Http,true,1,"0123456789abcdef0123456789abcdef0")==R::Invalid); CHECK(call(T::Http,true,1,"0123456789abcdef0123456789abcde<")==R::Invalid);
	CHECK(call(T::Http,false)==R::Denied && call(T::Http,true,0)==R::Denied && call(T::ConfigHid)==R::Denied && call(T::VerifiedHttps)==R::Denied);
	const auto generation=access.generation(); CHECK(access.select(M::Secure,true)); CHECK(call()==R::Denied && call(T::VerifiedHttps)==R::Ok);
	CHECK(ManagerHttpUi::render(request,access,T::VerifiedHttps,true,1,generation,token,out.data(),out.size(),n)==R::Denied && n==0);
	request.post=true; CHECK(call(T::VerifiedHttps)==R::Unsupported); request.post=false;
	request.path={"/else",5}; CHECK(call(T::VerifiedHttps)==R::Unsupported); request.path={"/",1};
	request.body={"a",1}; CHECK(call(T::VerifiedHttps)==R::Invalid); request.body={};
	CHECK(access.select(M::Paired,true)); CHECK(call(T::PairedEncrypted)==R::Denied); access.stop(); CHECK(call()==R::Denied);
	if(emit){ std::cout<<response; }
}
int main(int argc,char** argv){ const bool emit=argc==2 && std::string(argv[1])=="--response"; testUi(emit); if(!emit){ std::cout<<"manager HTTP UI tests PASS\n"; } }

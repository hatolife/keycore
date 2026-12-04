#include <keycore/manager_http_history_ui.hpp>
#include <array>
#include <cstdlib>
#include <iostream>
#include <string>
using namespace keycore;
#define CHECK(x) do { if(!(x)){ std::cerr<<__LINE__<<": "<<#x<<'\n'; std::exit(1); } }while(false)
using R=ManagerUiResult; using M=ManagerMode; using T=ManagerTransport;
void testUi(bool emit){
	constexpr char token[]="0123456789abcdef0123456789abcdef";
	const ManagerHttpPolicy policy{"keycore.local","http://keycore.local",token,1024};
	const std::string get="GET / HTTP/1.1\r\nHost: keycore.local\r\n\r\n";
	ManagerHttpRequest request;
	CHECK(ManagerHttp::parse(get.data(),get.size(),policy,request)==ManagerHttpResult::Ok);
	ManagerAccess access({true,true,true}); std::array<char,12288> out{}; std::size_t n=0;
	auto call=[&](T transport=T::Http,bool usb=true,std::uint64_t channel=1,std::size_t capacity=12288){ return ManagerHttpHistoryUi::render(request,access,transport,usb,channel,access.generation(),token,out.data(),capacity,n); };
	CHECK(call()==R::Denied && n==0); CHECK(access.select(M::Basic,true)); CHECK(call()==R::Ok);
	const std::string response(out.data(),n); const auto split=response.find("\r\n\r\n"); CHECK(split!=std::string::npos);
	const auto body=response.substr(split+4);
	CHECK(response.find("Content-Length: "+std::to_string(body.size())+"\r\n")!=std::string::npos);
	CHECK(body.find(token)!=std::string::npos && body.find("/api/v1/configuration")!=std::string::npos && body.find("/api/v1/keymap")==std::string::npos && body.find("/api/v1/history-diagnostic")!=std::string::npos);
	CHECK(body.find("/api/v1/history-save")==std::string::npos && body.find("/api/v1/apply")==std::string::npos);
	const auto size=n; CHECK(size>5120 && size<=12288); CHECK(call(T::Http,true,1,size)==R::Ok && n==size);
	out.fill('x'); CHECK(call(T::Http,true,1,size-1)==R::TooSmall && n==0 && out.front()=='x' && out.back()=='x');
	CHECK(call(T::Http,false)==R::Denied && call(T::Http,true,0)==R::Denied && call(T::VerifiedHttps)==R::Denied);
	CHECK(ManagerHttpHistoryUi::render(request,access,T::Http,true,1,access.generation(),"abc",out.data(),out.size(),n)==R::Invalid && n==0);
	CHECK(ManagerHttpHistoryUi::render(request,access,T::Http,true,1,access.generation()-1,token,out.data(),out.size(),n)==R::Denied && n==0);
	request.post=true; CHECK(call()==R::Unsupported); request.post=false;
	request.body={"a",1}; CHECK(call()==R::Invalid); request.body={};
	CHECK(access.select(M::Secure,true)); CHECK(call(T::VerifiedHttps)==R::Denied); CHECK(call()==R::Denied);
	if(emit){ std::cout<<response; }
}
int main(int argc,char** argv){ const bool emit=argc==2 && std::string(argv[1])=="--response"; testUi(emit); if(!emit){ std::cout<<"manager HTTP history UI tests PASS\n"; } }

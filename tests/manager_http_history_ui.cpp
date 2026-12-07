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
	ManagerAccess access({true,true,true}); std::array<char,16384> out{}; std::size_t n=0;
	auto call=[&](T transport=T::Http,bool usb=true,std::uint64_t channel=1,std::size_t capacity=16384){ return ManagerHttpHistoryUi::render(request,access,transport,usb,channel,access.generation(),token,out.data(),capacity,n); };
	CHECK(call()==R::Denied && n==0); CHECK(access.select(M::Basic,true)); CHECK(call()==R::Ok);
	const std::string response(out.data(),n); const auto split=response.find("\r\n\r\n"); CHECK(split!=std::string::npos);
	const auto body=response.substr(split+4);
	CHECK(response.find("Content-Length: "+std::to_string(body.size())+"\r\n")!=std::string::npos);
	CHECK(body.find(token)!=std::string::npos && body.find("/api/v1/configuration")!=std::string::npos && body.find("/api/v1/keymap")==std::string::npos && body.find("/api/v1/history-diagnostic")!=std::string::npos);
	CHECK(body.find("/api/v1/history-save")==std::string::npos && body.find("/api/v1/apply")==std::string::npos);
	const auto size=n; CHECK(size>5120 && size<=16384); CHECK(call(T::Http,true,1,size)==R::Ok && n==size);
	out.fill('x'); CHECK(call(T::Http,true,1,size-1)==R::TooSmall && n==0 && out.front()=='x' && out.back()=='x');
	CHECK(call(T::Http,false)==R::Denied && call(T::Http,true,0)==R::Denied && call(T::VerifiedHttps)==R::Denied);
	CHECK(ManagerHttpHistoryUi::render(request,access,T::Http,true,1,access.generation(),"abc",out.data(),out.size(),n)==R::Invalid && n==0);
	CHECK(ManagerHttpHistoryUi::render(request,access,T::Http,true,1,access.generation()-1,token,out.data(),out.size(),n)==R::Denied && n==0);
	request.post=true; CHECK(call()==R::Unsupported); request.post=false;
	request.body={"a",1}; CHECK(call()==R::Invalid); request.body={};
	// 実機の分割配信では静的HTMLを作業バッファにコピーしない。
	for(const bool edit:{false,true}){
		request.path=edit?ManagerHttpView{"/history",8}:ManagerHttpView{"/",1};
		std::array<char,5120> prefix{}; ManagerHttpView tail{};
		CHECK(ManagerHttpHistoryUi::render(request,access,T::Http,true,1,access.generation(),token,prefix.data(),prefix.size(),n,edit,&tail)==R::Ok);
		CHECK(n<=prefix.size() && tail.data && tail.size>5120);
		const std::string combined=std::string(prefix.data(),n)+std::string(tail.data,tail.size);
		const auto pos=combined.find("\r\n\r\n"); CHECK(pos!=std::string::npos);
		CHECK(combined.find("Content-Length: "+std::to_string(combined.size()-pos-4)+"\r\n")!=std::string::npos);
		CHECK(combined.find(token)!=std::string::npos && combined.find("Content-Security-Policy:")!=std::string::npos);
		if(!edit){ CHECK(combined==response); }
		CHECK(ManagerHttpHistoryUi::render(request,access,T::Http,true,1,access.generation(),token,prefix.data(),1,n,edit,&tail)==R::TooSmall && !n && !tail.data && !tail.size);
	}
	request.path={"/",1};
	CHECK(access.select(M::Secure,true)); CHECK(call(T::VerifiedHttps)==R::Denied); CHECK(call()==R::Denied);
	if(emit){ std::cout<<response; }
}
int main(int argc,char** argv){ const bool emit=argc==2 && std::string(argv[1])=="--response"; testUi(emit); if(!emit){ std::cout<<"manager HTTP history UI tests PASS\n"; } }

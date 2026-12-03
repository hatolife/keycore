#include "manager_cm_identity.hpp"
#include <keycore/manager_http_exchange.hpp>
#include <keycore/manager_http_passkey_route.hpp>
#include <chrono>
#include <string>
using namespace keycore;
// ローカル試験専用C ABI。実製品にはリンクしない。Pythonが隔離CTAPエミュレーターを所有する。
extern "C" {
struct TestRow { std::uint32_t lengths[6]; std::uint8_t text[4][256],credential[4096],user[64]; };
struct TestOps {
	int (*auth)(const std::uint8_t*,std::size_t);
	void (*invalidate)();
	int (*info)(std::uint64_t*,std::uint32_t*,std::uint32_t*);
	int (*read)(std::uint32_t,TestRow*);
	int (*erase)(std::uint64_t,std::uint32_t,const std::uint8_t*,std::size_t);
};
}
namespace {
using S=ManagerHttpStatus;
struct Clock {
	const std::chrono::steady_clock::time_point start=std::chrono::steady_clock::now();
	std::uint32_t operator()() const{ return static_cast<std::uint32_t>(std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now()-start).count()); }
};
struct Provider {
	const TestOps& ops;
	std::uint64_t serial=0,active=0;
	void invalidate(){ active=0; ops.invalidate(); }
	std::uint64_t grant() const{ return active; }
	bool authenticate(const std::uint8_t* pin,std::size_t size){ if(!ops.auth(pin,size)){ return false; } active=++serial; return true; }
	bool info(std::uint64_t grant,ManagerPasskeyInfo& out){ return grant && grant==active && ops.info(&out.revision,&out.existing,&out.remaining); }
	static bool convert(const TestRow& src,ManagerCmRecord& out){
		ManagerPasskeyText* fields[]={&out.display.rp,&out.display.service,&out.display.account,&out.display.name};
		for(unsigned i=0;i<4;++i){ if(src.lengths[i]>256){ return false; } fields[i]->size=static_cast<std::uint16_t>(src.lengths[i]); std::memcpy(fields[i]->data,src.text[i],src.lengths[i]); }
		out.credential=src.credential; out.credentialSize=src.lengths[4]; out.user=src.user; out.userSize=src.lengths[5]; return out.valid();
	}
	template<class Visit> bool withRecord(std::uint64_t grant,std::uint32_t index,Visit visit){
		TestRow src{}; ManagerCmRecord row{};
		return grant && grant==active && ops.read(index,&src) && convert(src,row) && visit(row);
	}
	template<class Verify> bool erase(std::uint64_t grant,std::uint64_t revision,std::uint32_t index,Verify verify){
		TestRow src{}; ManagerCmRecord row{};
		return grant && grant==active && ops.read(index,&src) && convert(src,row) && verify(row) && ops.erase(revision,index,row.credential,row.credentialSize);
	}
};
struct Test {
	Clock clock;
	ManagerAccess access{{false,true,false}};
	ManagerOwnerSession owner{access}; ManagerWriteCoordinator coordinator{access,owner};
	Provider provider; ManagerCmSession<Provider> cm{access,owner,coordinator,provider}; ManagerCmIdentity digest;
	using Backend=ManagerCmBackend<Provider,Clock,ManagerCmIdentity>;
	Backend backend{cm,provider,clock,digest}; ManagerPasskeys<Backend> service{access,owner,coordinator,backend}; ManagerPasskeyHttpRoute<Backend,ManagerCmSession<Provider>> route{access,owner,service,cm};
	ManagerHttpChannel<> channel{access,"keycore.local","http://keycore.local","https://keycore.local",1024,[](void* p,std::uint64_t c){ static_cast<Test*>(p)->route.channelClosed(c); },this};
	ManagerHttpExchange<> exchange{channel};
	ManagerHttpPeer peer{}; std::string token,body; std::uint64_t connection=0; S status=S::Failed;
	explicit Test(const TestOps& ops):provider{ops}{}
	bool send(const std::string& request,bool get=false){
		++connection; status=S::Failed; body.clear(); route.clearResponse();
		if(!exchange.begin(connection,ManagerTransport::VerifiedHttps,true,clock()) || exchange.append(connection,clock(),request.data(),request.size())!=ManagerHttpResult::Ok){ return false; }
		if(!exchange.prepare(connection,[&](){ return clock(); },[](std::uint8_t* p,std::size_t n){ std::memset(p,0x5a,n); return true; },[&](const ManagerHttpRequest&,const ManagerHttpPeer& p,const char* csrf,char* out,std::size_t capacity,std::size_t& written){
			peer=p; token=csrf; status=S::Ok; return ManagerHttpResponse::header(S::Ok,0,nullptr,out,capacity,written);
		},[&](const ManagerHttpRequest& req,const ManagerHttpPeer& p,std::uint32_t now,std::uint8_t* out,std::size_t capacity,std::size_t& written){ return status=route.dispatch(req,p,now,out,capacity,written); })){ return false; }
		ManagerHttpView response{};
		if(!exchange.view(connection,clock(),[&](const ManagerHttpPeer& p){ return get || status!=S::Ok || route.permit(p,clock()); },response)){ return false; }
		const std::string wire(response.data,response.size); const auto split=wire.find("\r\n\r\n"); if(split==std::string::npos){ return false; }
		body=wire.substr(split+4); const bool finished=exchange.finish(connection,clock(),true); route.clearResponse(); return finished;
	}
	bool post(const char* path,const std::string& data,S expected){
		const std::string request=std::string("POST /api/v1/passkeys-")+path+" HTTP/1.1\r\nHost: keycore.local\r\nOrigin: https://keycore.local\r\nContent-Type: application/octet-stream\r\nContent-Length: "+std::to_string(data.size())+"\r\nX-KeyCore-CSRF: "+token+"\r\n\r\n"+data;
		return send(request) && status==expected && (expected==S::Ok || body.empty());
	}
	static std::string number(std::uint64_t v,unsigned n=8){ std::string data(n,'\0'); for(unsigned i=0;i<n;++i){ data[i]=static_cast<char>(v>>(8*i)); } return data; }
	std::uint64_t readNumber(unsigned at,unsigned n){ std::uint64_t v=0; for(unsigned i=0;i<n;++i){ v|=std::uint64_t(static_cast<unsigned char>(body.at(at+i)))<<(8*i); } return v; }
	int run(const char* pin,const char* targetRp){
		if(!access.select(ManagerMode::Secure,true) || !send("GET / HTTP/1.1\r\nHost: keycore.local\r\n\r\n",true)){ return 1; }
		if(!post("cm-authenticate",pin,S::Denied)){ return 2; }
		const auto login=owner.beginLogin(peer.channel,peer.transport,clock()); if(!login || !owner.complete(peer.channel,login,true,clock())){ return 3; }
		if(!post("open","",S::Denied) || !post("cm-authenticate","99999999",S::Denied) || !post("cm-authenticate",pin,S::Ok)){ return 4; }
		if(!post("open","",S::Ok) || body.size()!=16 || readNumber(8,4)!=2){ return 5; }
		const auto view=readNumber(0,8); std::uint32_t index=2;
		for(unsigned i=0;i<2;++i){
			if(!post("read",number(view)+number(i,4),S::Ok) || body.size()<8){ return 6; }
			const auto n=readNumber(0,2); if(n>body.size()-2){ return 7; }
			if(body.substr(2,n)==targetRp){ index=i; }
		}
		if(index>=2 || !post("read",number(view)+number(index,4),S::Ok) || !post("delete-prepare",number(view)+number(index,4)+std::string(1,'\1'),S::Ok) || body.size()!=8){ return 8; }
		const auto target=readNumber(0,8);
		if(!post("delete-auth-begin",number(target),S::Ok) || body.size()!=4 || !owner.complete(peer.channel,static_cast<std::uint32_t>(readNumber(0,4)),true,clock()) || !coordinator.physical(1,clock())){ return 9; }
		if(!post("delete-commit",number(target),S::Ok) || !post("delete-commit",number(target),S::Denied)){ return 10; }
		if(!post("open","",S::Ok) || body.size()!=16 || readNumber(8,4)!=1){ return 11; }
		if(!post("read",number(readNumber(0,8))+number(0,4),S::Ok) || body.size()<8 || body.substr(2,readNumber(0,2))==targetRp){ return 12; }
		exchange.close(); if(provider.grant()){ return 13; } return 0;
	}
};
}
extern "C" int keycore_test_cm(const TestOps* ops,const char* pin,const char* targetRp){ if(!ops || !pin || !targetRp){ return -1; } try{ Test test(*ops); return test.run(pin,targetRp); }catch(...){ return -2; } }

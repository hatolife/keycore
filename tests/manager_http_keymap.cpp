#include <manager_http_keymap.hpp>
#include <keycore/manager_http_slot.hpp>
#include <cstdlib>
#include <iostream>
#include <string>
using namespace keycore;
#define CHECK(x) do { if(!(x)){ std::cerr<<__LINE__<<": "<<#x<<'\n'; std::exit(1); } }while(false)
using R=ManagerKeymapResult; using M=ManagerMode; using T=ManagerTransport; using A=ManagerSettingApproval;
void testApi(){
	constexpr std::uint32_t board=7; Action live[2]{key(4),key(5)},desired[2]{key(6),key(7)}; DynamicKeymap map(live,2,1),other(desired,2,1);
	ManagerAccess access({true,true,false},{true,A::Both,A::Physical}); ManagerOwnerSession owner(access); ManagerWriteCoordinator c(access,owner); ManagerHttpKeymap<2> api(map,board,access,c);
	ManagerHttpSlot<> slot; std::uint32_t now=100; ManagerHttpPeer peer{1,access.generation(),T::Http,true};
	std::array<std::uint8_t,24> image{},output{}; CHECK(saveKeymap(other,board,image.data(),image.size())); std::size_t written=0;
	auto body=[&](){ return std::string(reinterpret_cast<const char*>(image.data()),image.size()); };
	auto call=[&](const std::string& path,const std::string& data,bool idle=true){
		const char* origin="http://keycore.local"; if(peer.transport==T::VerifiedHttps){ origin="https://keycore.local"; }
		const ManagerHttpPolicy p{"keycore.local",origin,"0123456789abcdef0123456789abcdef",1024};
		const auto request="POST /api/v1/"+path+" HTTP/1.1\r\nHost: keycore.local\r\nOrigin: "+origin+"\r\nContent-Length: "+std::to_string(data.size())+"\r\nContent-Type: application/octet-stream\r\nX-KeyCore-CSRF: 0123456789abcdef0123456789abcdef\r\n\r\n"+data;
		CHECK(slot.begin(peer.channel,peer.generation,now,p)); CHECK(slot.append(peer.channel,peer.generation,now,request.data(),request.size())==ManagerHttpResult::Ok); ManagerHttpRequest decoded; CHECK(slot.take(peer.channel,peer.generation,now,decoded));
		const auto result=api.handle(decoded,peer,now,idle,output.data(),output.size(),written); CHECK(slot.finish(peer.channel)); return result;
	};
	CHECK(call("keymap","")==R::Denied); CHECK(access.select(M::Basic,true)); peer.generation=access.generation();
	CHECK(call("keymap","")==R::Ok && written==image.size() && output[12]==4);
	const auto read=c.beginRead(now); CHECK(read && call("keymap","")==R::Busy && !written && c.finishRead(read));
	const auto activeFido=c.beginFido(); CHECK(activeFido && call("keymap","")==R::Busy && !written && c.finishFido(activeFido));
	CHECK(call("keymap","")==R::Ok && written==image.size()); CHECK(call("apply-prepare",body())==R::Denied); // Basicで再認証必須設定を迂回しない。
	CHECK(call("raw-ctap","")==R::Unsupported && call("save","")==R::Unsupported);
	CHECK(access.select(M::Secure,true)); peer.generation=access.generation(); CHECK(call("keymap","")==R::Denied);
	peer.transport=T::VerifiedHttps; CHECK(call("apply-prepare",body())==R::Denied);
	auto login=owner.beginLogin(1,T::VerifiedHttps,now); CHECK(login && owner.complete(1,login,true,now));
	peer.usbManagement=false; CHECK(call("keymap","")==R::Denied); peer.usbManagement=true;
	image[12]^=1; CHECK(call("apply-prepare",body())==R::Invalid); image[12]^=1;
	auto reserve=[&](){ CHECK(call("apply-prepare",body(),false)==R::Ok && written==8); return std::string(reinterpret_cast<const char*>(output.data()),8); };
	auto id=reserve(); CHECK(live[0].usage==4); CHECK(call("apply-prepare",body())==R::Busy);
	CHECK(call("keymap","")==R::Busy && !written);
	peer.channel=2; CHECK(call("apply-commit",id)==R::Denied); peer.channel=1;
	CHECK(c.physical(1,now)); CHECK(call("apply-commit",id)==R::Denied && live[0].usage==4);
	id=reserve(); CHECK(c.physical(2,now)); const auto target=static_cast<unsigned char>(id[0]); auto auth=api.beginReauth(peer,target,now); CHECK(auth && owner.complete(1,auth,true,now));
	image[12]=8; CHECK(call("apply-commit",id)==R::Ok && live[0].usage==6 && live[1].usage==7); image[12]=6;
	CHECK(call("apply-commit",id)==R::Denied); id=reserve(); CHECK(c.physical(3,now)); auth=api.beginReauth(peer,static_cast<unsigned char>(id[0]),now); CHECK(auth && owner.complete(1,auth,true,now));
	CHECK(map.set(0,0,key(9))); CHECK(call("apply-commit",id)==R::Conflict && live[0].usage==9);
	id=reserve(); auto fido=c.beginFido(); CHECK(fido && c.finishFido(fido)); CHECK(call("apply-commit",id)==R::Denied);
	id=reserve(); CHECK(c.physical(4,now)); auth=api.beginReauth(peer,static_cast<unsigned char>(id[0]),now); CHECK(auth && owner.complete(1,auth,true,now)); CHECK(call("apply-commit",id,false)==R::Busy && live[0].usage==9);
	id=reserve(); CHECK(call("apply-cancel",id)==R::Ok); CHECK(call("apply-commit",id)==R::Denied);
	id=reserve(); now+=30000; CHECK(call("apply-commit",id)==R::Denied && live[0].usage==9);
	peer.connection=11; id=reserve(); CHECK(api.permit(peer,now)); api.responseComplete(11,true,now);
	peer.connection=12; auth=api.beginReauth(peer,static_cast<unsigned char>(id[0]),now); CHECK(auth && api.permit(peer,now));
	api.responseComplete(12,false,now); CHECK(!owner.complete(1,auth,true,now)); CHECK(call("apply-commit",id)==R::Denied && live[0].usage==9);
	peer.connection=13; id=reserve(); api.responseComplete(12,false,now); CHECK(api.permit(peer,now)); api.responseComplete(13,true,now);
	peer.connection=14; auth=api.beginReauth(peer,static_cast<unsigned char>(id[0]),now); CHECK(auth && owner.complete(1,auth,true,now)); api.responseComplete(14,true,now); api.responseComplete(14,false,now);
	CHECK(c.physical(5,now)); CHECK(call("apply-commit",id)==R::Ok && live[0].usage==6);
}
void testBasic(){
	Action live[1]{key(4)},desired[1]{key(5)}; DynamicKeymap map(live,1,1),other(desired,1,1);
	ManagerAccess access({true,false,false}); ManagerOwnerSession owner(access); ManagerWriteCoordinator c(access,owner); ManagerHttpKeymap<1> api(map,8,access,c); CHECK(access.select(M::Basic,true));
	ManagerHttpPeer peer{1,access.generation(),T::Http,true}; std::array<std::uint8_t,20> data{},out{}; CHECK(saveKeymap(other,8,data.data(),data.size())); std::size_t n=0;
	ManagerHttpRequest req{true,{"/api/v1/apply-prepare",21},{reinterpret_cast<const char*>(data.data()),data.size()}};
	peer.connection=1; CHECK(api.handle(req,peer,1,false,out.data(),out.size(),n)==R::Ok && n==8);
	CHECK(api.permit(peer,1)); api.responseComplete(1,false,1);
	ManagerHttpRequest commit{true,{"/api/v1/apply-commit",20},{reinterpret_cast<const char*>(out.data()),8}};
	CHECK(api.handle(commit,peer,2,true,nullptr,0,n)==R::Denied && live[0].usage==4);
	peer.connection=2; CHECK(api.handle(req,peer,2,false,out.data(),out.size(),n)==R::Ok && n==8);
	api.poll(30002); CHECK(!api.permit(peer,30002)); api.responseComplete(2,false,30002);
	peer.connection=3; CHECK(api.handle(req,peer,30003,false,out.data(),out.size(),n)==R::Ok && n==8);
	api.responseComplete(2,false,30003); CHECK(api.permit(peer,30003)); api.responseComplete(3,true,30003);
	CHECK(c.physical(1,30004)); req.path={"/api/v1/apply-commit",20}; req.body={reinterpret_cast<const char*>(out.data()),8};
	CHECK(api.handle(req,peer,30005,true,nullptr,0,n)==R::Ok && live[0].usage==5);
}
int main(){ testApi(); testBasic(); std::cout<<"manager HTTP keymap tests PASS\n"; }

#include <keycore/manager_owner_session.hpp>
#include <cstdlib>
#include <iostream>
using namespace keycore;
#define CHECK(x) do { if(!(x)){ std::cerr<<__LINE__<<": "<<#x<<'\n'; std::exit(1); } }while(false)
using M=ManagerMode; using T=ManagerTransport; using O=ManagerOperation;
void testOwner(){
	ManagerAccess access({true,true,false}); ManagerOwnerSession session(access);
	std::uint32_t now=0;
	auto login=[&](std::uint64_t channel=1){ auto id=session.beginLogin(channel,T::VerifiedHttps,now); CHECK(id); CHECK(session.complete(channel,id,true,now)); return id; };
	auto grant=[&](O op,std::uint64_t target){ auto id=session.beginReauth(1,op,target,now); CHECK(id && session.complete(1,id,true,now)); return id; };
	CHECK(!session.beginLogin(1,T::VerifiedHttps,now)); CHECK(access.select(M::Basic,true)); CHECK(!session.beginLogin(1,T::VerifiedHttps,now)); CHECK(access.select(M::Secure,true));
	CHECK(!session.beginLogin(0,T::VerifiedHttps,now) && !session.beginLogin(1,T::Http,now));
	auto id=session.beginLogin(1,T::VerifiedHttps,now); CHECK(id && !session.beginLogin(2,T::VerifiedHttps,now));
	CHECK(!session.complete(2,id,true,now) && !session.complete(1,id+1,true,now)); CHECK(!session.complete(1,id,false,now) && !session.authenticated(1,now));
	id=session.beginLogin(1,T::VerifiedHttps,now); now=120000; CHECK(!session.complete(1,id,true,now));
	id=login(); CHECK(!session.complete(1,id,true,now) && !session.authenticated(2,now) && !session.beginLogin(2,T::VerifiedHttps,now));
	CHECK(session.admit(1,O::ReadPasskeys,0,false,now) && !session.admit(2,O::ReadPasskeys,0,false,now)); CHECK(!session.admit(1,O::PublicInfo,0,false,now));
	CHECK(!session.admit(1,O::DeletePasskey,7,false,now)); CHECK(!session.beginReauth(1,O::ReadPasskeys,7,now) && !session.beginReauth(1,O::DeletePasskey,0,now));
	grant(O::DeletePasskey,7); CHECK(!session.admit(1,O::DeletePasskey,8,false,now) && !session.admit(1,O::DeletePasskey,7,false,now));
	grant(O::DeletePasskey,7); CHECK(!session.admit(1,O::DeletePasskey,7,false,now) && !session.admit(1,O::DeletePasskey,7,true,now));
	grant(O::DeletePasskey,7); CHECK(session.admit(1,O::DeletePasskey,7,true,now) && !session.admit(1,O::DeletePasskey,7,true,now));
	grant(O::FactoryReset,1); CHECK(!session.admit(1,O::FactoryReset,1,false,now) && !session.admit(1,O::FactoryReset,1,true,now));
	grant(O::FactoryReset,1); CHECK(session.admit(1,O::FactoryReset,1,true,now));
	// 同じ対象番号でも台帳とキーボード履歴の再認証は相互流用しない。
	grant(O::ExportBackup,5); CHECK(!session.admit(1,O::ExportHistoryBackup,5,false,now));
	grant(O::ExportHistoryBackup,5); CHECK(!session.admit(1,O::ExportBackup,5,false,now));
	grant(O::ExportHistoryBackup,5); CHECK(session.admit(1,O::ExportHistoryBackup,5,false,now));
	grant(O::ExportBackup,5); now+=30000; CHECK(!session.admit(1,O::ExportBackup,5,false,now));
	CHECK(session.admit(1,O::ReadOtpCode,0,false,now)); now+=300000; CHECK(!session.authenticated(1,now));
	login(); for(unsigned i=0;i<5;++i){ now+=299000; CHECK(session.admit(1,O::ReadPasskeys,0,false,now)); }
	now+=200000; CHECK(session.admit(1,O::ReadPasskeys,0,false,now)); now+=105000; CHECK(!session.authenticated(1,now));
	login(); grant(O::DeletePasskey,7); CHECK(access.select(M::Secure,true)); CHECK(!session.authenticated(1,now) && !session.admit(1,O::DeletePasskey,7,false,now));
	login(); id=session.beginReauth(1,O::DeletePasskey,7,now); session.channelClosed(1); CHECK(!session.complete(1,id,true,now));
	login(); --now; CHECK(!session.authenticated(1,now));
}
void testWrap(){
	ManagerAccess access({false,true,false}); CHECK(access.select(M::Secure,true)); ManagerOwnerSession session(access);
	std::uint32_t now=0xfffffff0u; auto id=session.beginLogin(1,T::VerifiedHttps,now); CHECK(id);
	now+=32; CHECK(session.complete(1,id,true,now)); now+=299999; CHECK(session.authenticated(1,now)); ++now; CHECK(!session.authenticated(1,now));
}
int main(){ testOwner(); testWrap(); std::cout<<"manager owner session tests PASS\n"; }

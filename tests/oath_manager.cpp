#include <keycore/manager_owner_session.hpp>
#include <cassert>
#include <initializer_list>
using namespace keycore;
using O=ManagerOperation;
int main(){
	ManagerAccess access({true,true,true}); ManagerOwnerSession session(access);
	assert(access.select(ManagerMode::Basic,true));
	assert(!session.beginLogin(1,ManagerTransport::VerifiedHttps,0));
	assert(access.select(ManagerMode::Secure,true));
	const auto login=session.beginLogin(1,ManagerTransport::VerifiedHttps,1);
	assert(login && session.complete(1,login,true,2));
	assert(session.admit(1,O::ReadOtpCode,1,false,3));
	assert(!session.admit(1,O::RequestOtpHid,1,false,4));
	assert(session.admit(1,O::RequestOtpHid,1,true,5));
	auto auth=[&](O op,std::uint64_t target,std::uint32_t now){ const auto id=session.beginReauth(1,op,target,now); assert(id && session.complete(1,id,true,now)); };
	for(auto op:{O::SynchronizeOtpTime,O::ReadOtpCodeFresh,O::RequestOtpHidFresh,O::RegisterOtp,O::DeleteOtp,O::ChangeOtpPolicy}){
		static std::uint32_t now=10;
		assert(!session.admit(1,op,1,true,now++));
		auth(op,1,now++);
		assert(!session.admit(1,op,2,true,now++));
		assert(!session.admit(1,op,1,true,now++));
		auth(op,1,now++);
		assert(session.admit(1,op,1,true,now++));
		assert(!session.admit(1,op,1,true,now++));
	}
	auth(O::RegisterOtp,1,100);
	assert(!session.admit(1,O::DeleteOtp,1,true,101));
	assert(!session.admit(1,O::RegisterOtp,1,true,102));
	auth(O::RequestOtpHidFresh,1,103);
	assert(!session.admit(1,O::RequestOtpHidFresh,1,false,104));
	assert(!session.admit(1,O::RequestOtpHidFresh,1,true,105));
	auth(O::SynchronizeOtpTime,1,106);
	assert(!session.admit(1,O::SynchronizeOtpTime,1,false,30106));
	session.channelClosed(1);
	assert(!session.admit(1,O::ReadOtpCode,1,true,30107));
}

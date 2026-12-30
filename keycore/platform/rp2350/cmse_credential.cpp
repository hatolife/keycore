// 0132。保護側の受信済み操作の進行と出力に限る。登録開始、鍵指定、本人確認を公開しない。
#include "cmse_credential.h"
#include "cmse_access.hpp"
#include "../../auth/element/credential_reply.hpp"

namespace keycore { namespace rp2350 {
std::uint32_t secureCredentialPoll(std::uint32_t ticket,CredentialReply& reply);
}}

namespace {
using namespace keycore::rp2350;
using Word=std::uint32_t;
using Byte=std::uint8_t;
static_assert(keycore::CredentialReply{}.bytes.size()==416,"credential response limit");
volatile Byte* output(Word address,Word bytes){ return cmse_access::checked(address,bytes,true,256,418); }
}

extern "C" __attribute__((cmse_nonsecure_entry)) Word keycore_credential_poll(Word ticket,Word address,Word bytes){
	if(!cmse_nonsecure_caller()){ return 0; }
	cmse_access::Entry entry(cmse_access::Service::Fido);
	if(!entry || !output(address,bytes)){ return 0; }
	keycore::CredentialReply reply{};
	cmse_access::Clear<keycore::CredentialReply> wipe(reply);
	const Word status=secureCredentialPoll(ticket,reply);
	auto* dest=output(address,bytes);
	if(!dest){ return 0; }
	const bool accepted=status==2 && reply.size<=reply.bytes.size() &&
		((reply.size==1 && reply.bytes[0]==0x19) || (reply.size>1 && !reply.bytes[0]));
	const Word n=accepted?reply.size:0;
	dest[0]=static_cast<Byte>(n); dest[1]=static_cast<Byte>(n>>8);
	for(unsigned i=0;i<reply.bytes.size();++i){ dest[i+2]=i<n?reply.bytes[i]:0; }
	return accepted?2:(status==1?1:0);
}

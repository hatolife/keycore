// 0093。Secure側だけにリンクする。設定・登録・削除・署名原文・チップ制御はNSへ公開しない。
#include "cmse_assertion.h"
#include "assertion_gateway.hpp"
#include "cmse_access.hpp"

namespace {
using namespace keycore::rp2350;
static_assert(sizeof(AssertionPacket)==104 && sizeof(AssertionReply)==73,"unexpected wire ABI");
volatile std::uint8_t* checked(std::uint32_t address,std::uint32_t size,bool write){
	return cmse_access::checked(address,size,write,write?128u:0u,write?sizeof(AssertionReply):sizeof(AssertionPacket));
}
}

extern "C" __attribute__((cmse_nonsecure_entry)) std::uint32_t keycore_assertion_begin(
		std::uint32_t address,std::uint32_t bytes){
	if(!cmse_nonsecure_caller()){ return 0; }
	cmse_access::Entry entry(cmse_access::Service::Fido);
	if(!entry){ return 0; }
	const auto* input=checked(address,bytes,false);
	if(!input){ return 0; }
	AssertionPacket packet;
	cmse_access::Clear<AssertionPacket> wipe(packet);
	for(std::size_t i=0;i<packet.size();++i){ packet[i]=input[i]; }
	// 共有領域を再読出しせず、Secure側のコピーだけを検証する。
	return secureBegin(packet);
}
extern "C" __attribute__((cmse_nonsecure_entry)) std::uint32_t keycore_assertion_poll(
		std::uint32_t ticket,std::uint32_t address,std::uint32_t bytes){
	if(!cmse_nonsecure_caller()){ return 0; }
	cmse_access::Entry entry(cmse_access::Service::Fido);
	if(!entry || !checked(address,bytes,true)){ return 0; }
	AssertionReply reply{};
	cmse_access::Clear<AssertionReply> wipe(reply);
	const auto result=securePoll(ticket,reply);
	auto* output=checked(address,bytes,true);
	if(!output){ return 0; }
	const bool ok=result==2 && reply[0] && reply[0]<reply.size();
	for(std::size_t i=0;i<reply.size();++i){ output[i]=ok && i<=reply[0]?reply[i]:0; }
	return ok?2:(result==1?1:0);
}

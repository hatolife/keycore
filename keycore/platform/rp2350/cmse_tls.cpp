// 0130。Secure側の単一コア・スレッドモードからのみ処理する。
#include "cmse_tls.h"
#include "tls_frame.hpp"
#include "cmse_access.hpp"

extern "C" std::uint8_t __keycore_tls_mailbox[];
namespace keycore { namespace rp2350 {
// 保護されたボード結合が実装する。登録・秘密取得・通信設定を通常側へ公開しない。
TlsProgress secureTlsStep(const TlsFrame& in,TlsFrame& out);
}}

namespace {
using namespace keycore::rp2350;
using Byte=std::uint8_t;
using Word=std::uint32_t;
static_assert(sizeof(TlsFrame)==1024,"fixed mailbox size");
TlsFrame incoming{},outgoing{};
volatile Byte* region(Word address,bool write){
	const auto base=reinterpret_cast<std::uintptr_t>(__keycore_tls_mailbox);
	if(!cmse_access::at(base,2048) || base%2048 || base>UINT32_MAX-2047 || address!=base+(write?1024u:0u)){ return nullptr; }
	if(!cmse_access::eligible()){ return nullptr; }
	const auto flags=CMSE_NONSECURE | (write?CMSE_MPU_READWRITE:CMSE_MPU_READ);
	return static_cast<volatile Byte*>(cmse_check_address_range(reinterpret_cast<void*>(address),1024,flags));
}
}

extern "C" __attribute__((cmse_nonsecure_entry)) std::uint32_t keycore_tls_step(Word in,Word out,Word size){
	if(!cmse_nonsecure_caller()){ return 0; }
	cmse_access::Entry entry(cmse_access::Service::Tls);
	if(!entry || size!=sizeof(TlsFrame)){ return 0; }
	const auto* source=region(in,false);
	if(!source || !region(out,true)){ return 0; }
	cmse_access::Clear<TlsFrame> clearIn(incoming),clearOut(outgoing);
	for(unsigned i=0;i<size;++i){ incoming[i]=source[i]; }
	outgoing={};
	const auto status=secureTlsStep(incoming,outgoing);
	const bool accepted=status>=TlsProgress::Receive && status<=TlsProgress::Complete;
	auto* dest=region(out,true);
	if(dest){ for(unsigned i=0;i<size;++i){ dest[i]=accepted?outgoing[i]:0; } }
	return dest && accepted?static_cast<Word>(status):0;
}

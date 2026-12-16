#pragma once
#include <bound_registry_records.hpp>
#include <manager_owner_log.hpp>
#include <manager_vault_snapshot.hpp>
namespace ss44_test {
using namespace keycore;
constexpr std::size_t N=1536;
struct Dummy {};
// 保存形式は実Codecを使用する。暗号・Flash・アンカーの代替ではない。
struct Store {
	using Format=VaultSnapshot<N,4>; using Records=Format::Records;
	Format format{{{{1,32},{2,OathRecordBytes},{3,OathRecordBytes},{4,OathBindingImage<4>::Bytes}}}};
	SecretBuffer<N> image;
	std::uint32_t generation=0; unsigned loads=0;
	template<class A,class G> bool load(SecretBuffer<N>& out,std::uint32_t& gen,const SecretBuffer<32>&,A&,G guard){ ++loads; if(!generation || !guard()){ return false; } std::copy_n(image.data(),N,out.data()); gen=generation; return true; }
	bool decode(Records& records,const SecretBuffer<N>& snapshot){ return format.decode(records,snapshot); }
	template<class A,class R,class G> OwnerLogWrite provision(const SecretBuffer<32>&,const Records& records,A&,R&,G guard){ if(generation || !guard() || !format.encode(image,records)){ return OwnerLogWrite::Failed; } generation=1; return OwnerLogWrite::Saved; }
	template<class A,class R,class G> OwnerLogWrite replace(std::uint32_t expected,const SecretBuffer<32>&,const Records& records,A&,R&,G guard){ if(expected!=generation){ return OwnerLogWrite::Conflict; } if(!guard() || !format.encode(image,records)){ return OwnerLogWrite::Failed; } ++generation; return OwnerLogWrite::Saved; }
};
}

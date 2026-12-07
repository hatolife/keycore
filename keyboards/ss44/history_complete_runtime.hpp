#pragma once
#include "history_compact_runtime.hpp"
#include <history_complete_configuration_image.hpp>
namespace ss44 {
// KCHI v2を既存のHistoryConfigurationTransactionへ接続する。作業領域は上位で排他して再利用する。
template<class MasterType> class HistoryCompleteRuntimeAdapter {
	using Runtime=HistoryCompactRuntimeAdapter<MasterType>;
	using Codec=typename Runtime::Codec;
	using Complete=keycore::HistoryCompleteConfigurationImage<Codec>;
	using Entry=typename Codec::Entry;
public:
	using Image=typename Complete::Image;
	using Legacy=typename Runtime::Workspace;
private:
	const std::uint64_t reserved_;
	Codec codec_;
	Runtime runtime_;
	Legacy& scratch_;
public:
	HistoryCompleteRuntimeAdapter(MasterType& master,keycore::DynamicKeymap& map,Legacy& scratch,std::uint64_t reserved):reserved_(reserved|ConfigEntryKeys|ConfigApprovalKeys),codec_(map,reserved_),runtime_(master,map),scratch_(scratch){}
	bool capture(Legacy& scratch,Image& out) const{
		out[0]=0; Entry e{};
		return runtime_.capture(scratch,reserved_,e) && Complete::encode(codec_,BoardId,e,scratch.config,out);
	}
	bool valid(const Image& image) const{ Entry e{}; return Complete::view(codec_,BoardId,image,scratch_.config,e); }
	bool matchesCaptured(const Image& image) const{
		Entry e{}; return Complete::view(codec_,BoardId,image,scratch_.config,e) && runtime_.matches(e,scratch_,reserved_);
	}
	bool apply(const Image& image,std::uint32_t now,bool allowed,bool remoteReleased){
		Entry e{};
		return allowed && remoteReleased && Complete::view(codec_,BoardId,image,scratch_.config,e) && runtime_.apply(e,reserved_,scratch_.config,now,allowed,remoteReleased) && matchesCaptured(image);
	}
};
using HistoryCompleteRuntime=HistoryCompleteRuntimeAdapter<Master>;
}

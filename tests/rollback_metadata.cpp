#include <algorithm>
#include <cstdint>
#include <cstdio>
#include <vector>
#include "metadata.h"

// 0136。固定版の変換処理で、実行不能な試験用メタデータだけを組み立てる。
// 物理行は指定できない。ROM用の開始印を出力せず、公開鍵・署名・ハッシュは空欄とする。
int main(){
	using Bytes=std::vector<std::uint8_t>;
	constexpr std::uint32_t base=0x10000000,ram=0x20000000,top=0x20082000;
	constexpr std::uint32_t copy=8192,data=256,skip=20;
	for(const std::uint32_t table:{180u,216u}){
		const auto last=base+copy+data;
		const auto n=copy+data+skip+table;
		const std::vector<load_map_item::entry> ranges={
			{0,ram,top-ram},{base,base,copy},{base+copy,ram+0x110,data},
			{last,last,skip},{last+skip,last+skip,table}};
		block tail(base+n,0x138-n);
		tail.items={
			std::make_shared<image_type_item>(0x1021),
			std::make_shared<version_item>(9,17,25,std::vector<std::uint16_t>{0xf100,0xf103}),
			std::make_shared<entry_point_item>(base+0x165,top),
			std::make_shared<load_map_item>(false,ranges),
			std::make_shared<hash_def_item>(1),
			std::make_shared<signature_item>(1,Bytes(64),Bytes(64)),
			std::make_shared<hash_value_item>(Bytes(32))};
		auto words=tail.to_words();
		if(words.size()!=72 || words.front()!=PICOBIN_BLOCK_MARKER_START){ return 1; }
		words[0]=0x5453434b;
		const auto bytes=words_to_lsb_bytes(words.begin(),words.end());
		if(std::fwrite(bytes.data(),1,bytes.size(),stdout)!=bytes.size()){ return 1; }
	}
	return std::fflush(stdout)!=0;
}

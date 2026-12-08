#include <paired_data.hpp>
#include <cstdlib>
#include <iostream>
using namespace keycore;
#define CHECK(x) do { if(!(x)){ std::cerr<<__LINE__<<": "<<#x<<'\n'; std::exit(1); } }while(false)
void testPairedCodec(){
	using Codec=OathPairedData<64,1536>;
	Codec::General g{}; Codec::Oath o{};
	std::array<std::uint8_t,16> vault{{1,2,3}};
	const auto header=[&](auto& image,std::uint8_t record,std::uint32_t generation,std::uint32_t size){
		image[0]='K'; image[1]='C'; image[2]='V'; image[3]='D'; image[4]=1;
		std::copy(vault.begin(),vault.end(),image.begin()+5); image[21]=record;
		for(unsigned i=0;i<4;++i){ image[25+i]=static_cast<std::uint8_t>(generation>>(8*i)); image[29+i]=static_cast<std::uint8_t>(size>>(8*i)); }
	};
	header(g,10,1,64); header(o,20,7,1536);
	Codec::Image before{},after{}; CHECK(Codec::encode(before,g,o) && Codec::valid(before));
	Codec::General readG{}; Codec::Oath readO{}; CHECK(Codec::decode(before,readG,readO) && readG==g && readO==o);
	g[25]=2; o[25]=8; g.back()=42; o.back()=43;
	CHECK(Codec::encode(after,g,o) && Codec::advancesBoth(before,after,vault));
	const auto saved=after;
	// 形式不正を拒否し、失敗時に出力を維持する。
	for(const auto offset: {0u,4u,5u,21u,25u,29u}){
		auto invalid=o; invalid[offset]^=invalid[offset]?invalid[offset]:1;
		if(offset==25){ invalid[offset]=0; }
		if(offset==21){ invalid[offset]=g[21]; }
		CHECK(!Codec::encode(after,g,invalid) && after==saved);
	}
	// 両保存庫の次世代・個体・レコードを個別に検査する。
	const std::size_t oath=8+g.size();
	for(const auto offset: {std::size_t{0},std::size_t{4},std::size_t{8+21},std::size_t{8+25},oath+21,oath+25,oath+29}){
		auto invalid=after; invalid[offset]^=1; CHECK(!Codec::advancesBoth(before,invalid,vault));
	}
	auto otherVault=vault; otherVault[0]^=1; CHECK(!Codec::advancesBoth(before,after,otherVault));
	CHECK(!Codec::advancesBoth(before,before,vault) && !Codec::advancesBoth(after,before,vault));
	for(unsigned i=0;i<4;++i){ g[25+i]=0xff; }
	CHECK(Codec::encode(before,g,o)); g[25]=0; g[26]=0; g[27]=0; g[28]=0; CHECK(!Codec::encode(after,g,o) && after==saved);
	g[25]=1; o[25]=9; CHECK(Codec::encode(after,g,o) && !Codec::advancesBoth(before,after,vault));
}
int main(){ testPairedCodec(); std::cout<<"OATH paired codec PASS\n"; }

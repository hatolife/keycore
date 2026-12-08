#include <manager_vault_snapshot.hpp>
#include <cstdlib>
#include <iostream>
using namespace keycore;
#define CHECK(x) do { if(!(x)){ std::cerr<<__LINE__<<": "<<#x<<'\n'; std::exit(1); } }while(false)
void testSnapshot(){
	constexpr std::size_t N=1536;
	using Format=VaultSnapshot<N,2>;
	const Format format({{{1,512},{2,512}}});
	const std::array<std::uint8_t,512> a{{1,2,3}},b{{4,5,6}};
	const Format::Records records{{{1,a.data(),a.size()},{2,b.data(),3}}};
	SecretBuffer<N> direct,original;
	std::fill_n(direct.data(),N,0xff);
	CHECK(format.encodeDisjoint(direct,records) && format.encode(original,records));
	CHECK(std::equal(direct.data(),direct.data()+N,original.data()));
	Format::Records views{}; CHECK(format.decode(views,direct));
	CHECK(views[0].size==a.size() && views[1].size==3 && std::equal(a.begin(),a.end(),views[0].data) && std::equal(b.begin(),b.begin()+3,views[1].data));
	const auto unchanged=[&](){ return std::equal(direct.data(),direct.data()+N,original.data()); };
	// 出力内参照は直接経路だけ拒否し、従来の経路では同じ形式を再構築する。
	CHECK(!format.encodeDisjoint(direct,views) && unchanged());
	CHECK(format.encode(direct,views) && unchanged());
	for(unsigned i=0;i<4;++i){
		auto invalid=records;
		switch(i){
			case 0: { invalid[1].id=1; break; }
			case 1: { invalid[1].size=513; break; }
			case 2: { invalid[1].data=nullptr; break; }
			case 3: { invalid[1].data=direct.data()+N-3; break; }
		}
		CHECK(!format.encodeDisjoint(direct,invalid) && unchanged());
	}
	const Format bad({{{2,512},{1,512}}}); CHECK(!bad.encodeDisjoint(direct,records) && unchanged());
	Format::Records empty{{{1,nullptr,0},{2,direct.data(),0}}};
	CHECK(format.encodeDisjoint(direct,empty) && format.decode(views,direct) && !views[0].size && !views[1].size);
	CHECK(std::all_of(direct.data()+9+8,direct.data()+9+8+512,[](std::uint8_t c){ return !c; }));
}
int main(){ testSnapshot(); std::cout<<"vault snapshot disjoint PASS\n"; }

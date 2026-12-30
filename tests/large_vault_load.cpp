#include "large_vault_fixture.hpp"
#include <numeric>

int main(){
	using namespace large_fixture;
	using Clock=std::chrono::steady_clock;
	using Duration=std::chrono::microseconds;
	Fixture f;
	DeviceKeys keys;
	REQUIRE(keys.start(boot(f.enrollment.device),f.enrollment,f.page));
	Storage data;
	Service remote(f);
	std::array<bool,192> actual{};
	Word generation=1;
	{
		Trial initial(f,keys,data,remote);
		REQUIRE(initial.vault.initialize(f.dek,initial.guard)==S::Ok);
		for(unsigned i=1;i<=192;++i){ REQUIRE(initial.put(generation++,i,f.factor)==S::Ok); }
	}
	data.erases.fill(0);
	data.pagesRead=data.pagesProgrammed=0;
	remote.reads=remote.writes=0;
	constexpr unsigned days=3653,edits=5,uses=10;
	auto start=Clock::now();
	std::uint64_t writeUs=0,readUs=0;
	for(unsigned day=0;day<days;++day){
		// 1区画への集中と全項目の巡回を組み合わせる。実時間の経過や物理劣化は模擬しない。
		Trial t(f,keys,data,remote);
		for(unsigned j=0;j<edits;++j){
			const unsigned i=j==0?0:(day*4+j-1)%actual.size();
			const auto before=Clock::now();
			const auto history=(day+j)%3?H::Discard:H::Retain;
			REQUIRE(t.put(generation,i+1,actual[i]?f.factor:f.other,history)==S::Ok);
			writeUs+=std::chrono::duration_cast<Duration>(Clock::now()-before).count();
			++generation;
			actual[i]=!actual[i];
		}
		for(unsigned j=0;j<uses;++j){
			const unsigned i=(day*uses+j)%actual.size();
			const auto before=Clock::now();
			REQUIRE(t.check(generation,i+1,actual[i]?f.other:f.factor)==S::Ok);
			readUs+=std::chrono::duration_cast<Duration>(Clock::now()-before).count();
		}
	}
	const auto elapsed=std::chrono::duration_cast<Duration>(Clock::now()-start);
	const auto erases=std::accumulate(data.erases.begin(),data.erases.end(),0u);
	REQUIRE(remote.writes==days*edits && erases==days*edits*3 && data.pagesProgrammed==33*days*edits);
	REQUIRE(remote.reads==2*days*(edits+uses));
	REQUIRE(*std::max_element(data.erases.begin(),data.erases.end())==(days*edits+1)/2);
	std::cout<<"days="<<days<<" updates="<<remote.writes<<" individualUses="<<days*uses<<" anchorReads="<<remote.reads
		<<" pagesRead="<<data.pagesRead<<" pagesProgrammed="<<data.pagesProgrammed<<" erases="<<erases
		<<" peakIndexOrLog="<<*std::max_element(data.erases.begin(),data.erases.begin()+4)
		<<" peakData="<<*std::max_element(data.erases.begin()+4,data.erases.end())<<'\n';
	std::cout<<"host_us="<<elapsed.count()<<" meanUpdateUs="<<writeUs/(days*edits)<<" meanUseUs="<<readUs/(days*uses)<<'\n';
	Trial reboot(f,keys,data,remote);
	REQUIRE(reboot.version()==generation);
	for(unsigned i=0;i<actual.size();++i){ REQUIRE(reboot.check(generation,i+1,actual[i]?f.other:f.factor)==S::Ok); }
	std::cout<<"Logical load and final readback PASS\n";
}

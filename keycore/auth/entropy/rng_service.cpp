#include "rng_service.h"
#include "ctr_drbg_backend.hpp"
#include "drbg_policy.hpp"
#if defined(ENABLE_EMULATION) && defined(__linux__)
#include <sys/random.h>
#include <cerrno>
#include <chrono>
namespace {
// Linuxの隔離ホスト試験用。非暗号乱数へのフォールバックは行わない。
struct Source {
	bool start(){ return true; }
	bool fill(unsigned char* output,std::size_t size){
		for(unsigned tries=0;size && tries<8;++tries){
			const auto n=getrandom(output,size,GRND_NONBLOCK);
			if(n<0 && errno==EINTR){ continue; }
			if(n<=0){ return false; }
			output+=n; size-=static_cast<std::size_t>(n);
		}
		return size==0;
	}
};
using Lock=std::mutex;
struct Clock {
	std::uint64_t operator()() const{ return static_cast<std::uint64_t>(std::chrono::duration_cast<std::chrono::microseconds>(std::chrono::steady_clock::now().time_since_epoch()).count()); }
};
}
#elif defined(KEYCORE_ENTROPY_EXPERIMENTAL_ROSC)
#include "pico.h"
#include "experimental_binary_source.hpp"
#include "hardware/structs/rosc.h"
#include "hardware/structs/clocks.h"
#include "hardware/clocks.h"
#include "pico/mutex.h"
#include "pico/time.h"
#if !PICO_RP2040
#error Experimental ROSC adapter requires RP2040
#endif
namespace {
// 0071の評価専用。実機でのエントロピー保証を得るまでは通常ビルドに接続しない。
struct Raw {
	bool start() const{ return (rosc_hw->status & ROSC_STATUS_ENABLED_BITS) && ((clocks_hw->clk[clk_sys].ctrl & CLOCKS_CLK_SYS_CTRL_AUXSRC_BITS) != (CLOCKS_CLK_SYS_CTRL_AUXSRC_VALUE_ROSC_CLKSRC << CLOCKS_CLK_SYS_CTRL_AUXSRC_LSB)); }
	bool sample(bool& bit){ if(!start()){ return false; } busy_wait_us_32(1); bit=(rosc_hw->randombit&1u)!=0; return true; }
};
using Source=keycore::ExperimentalBinarySource<Raw>;
struct Lock {
	mutex_t mutex;
	Lock(){ mutex_init(&mutex); }
	void lock(){ mutex_enter_blocking(&mutex); }
	void unlock(){ mutex_exit(&mutex); }
};
struct Clock { std::uint64_t operator()() const{ return time_us_64(); } };
}
#else
#error No evaluated entropy source; use only an explicit isolated test configuration
#endif
namespace {
struct Service {
#if defined(KEYCORE_ENTROPY_EXPERIMENTAL_ROSC) && !defined(ENABLE_EMULATION)
	Raw raw;
	Source source{raw};
#else
	Source source;
#endif
	using Backend=keycore::CtrDrbgBackend<Source>;
	Backend backend{source};
	Lock lock;
	Clock clock;
	keycore::DrbgPolicy<Backend,Lock,Clock> policy{backend,lock,clock};
};
// 初期化はrandom_initから実行し、マルチコア開始前にインスタンスを構築する。
Service& service(){ static Service instance; return instance; }
}
extern "C" int keycore_rng_initialize(){ return service().policy.initialize()?0:-1; }
extern "C" int keycore_rng_available(){ return service().policy.available()?0:-1; }
extern "C" int keycore_rng_reseed(){ return service().policy.requestReseed()?0:-1; }
extern "C" int keycore_rng_fill(std::uint8_t* out,std::size_t size){
	if(!out || !size || size>1024){ return -1; }
	if(service().policy.generateMany(out,size)){ return 0; }
	mbedtls_platform_zeroize(out,size); return -1;
}
extern "C" int keycore_rng_supplement(const std::uint8_t* data,std::size_t size){ return service().policy.supplement(data,size)?0:-1; }

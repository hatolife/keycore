#include "../keycore/platform/rp2040/runtime_heap_control.h"
#include "../keycore/auth/oath/otp.hpp"
#include "../keycore/auth/secret/manager_inventory_binding.hpp"
#include <mbedtls/bignum.h>
#include <algorithm>
#include <array>
#include <cstdlib>
#include <iostream>
#define CHECK(x) do{ if(!(x)){ std::cerr<<__LINE__<<": "<<#x<<'\n'; std::exit(1); } }while(false)
// 合成入力だけを扱うホスト試験。実ファームウェアの限定calloc処理を確保器ラッパーとして使用する。
static keycore_heap_metrics_t metrics{};
static unsigned calls=0,failAt=0;
extern "C" void* __real_calloc(size_t count,size_t size);
static void* allocate(size_t count,size_t size){
	++calls;
	if(failAt && calls==failAt){ return nullptr; }
	return __real_calloc(count,size);
}
extern "C" void* __wrap_calloc(size_t count,size_t size){ return keycore_heap_try_calloc(&metrics,count,size,allocate); }
static void reset(unsigned n){ metrics={}; calls=0; failAt=n; }
static void checkMetrics(unsigned n){ CHECK(metrics.try_requests==calls && metrics.try_failed==(n?1u:0u) && (!n || calls>=n)); }
// HMAC内部の各確保失敗を順に検査し、OTPコードが更新されないことと再実行を確認する。
void testOtp(){
	const std::uint8_t seed[]={'1','2','3','4','5','6','7','8','9','0','1','2','3','4','5','6','7','8','9','0'};
	for(auto hash:{keycore::OtpHash::Sha1,keycore::OtpHash::Sha256,keycore::OtpHash::Sha512}){
		reset(0);
		std::uint32_t expected=0;
		CHECK(keycore::hotp(hash,seed,sizeof(seed),0,6,expected));
		if(hash==keycore::OtpHash::Sha1){ CHECK(expected==755224); }
		const auto count=calls;
		CHECK(count>0); checkMetrics(0);
		for(unsigned n=1;n<=count;++n){
			reset(n);
			std::uint32_t code=UINT32_MAX;
			CHECK(!keycore::hotp(hash,seed,sizeof(seed),0,6,code) && code==UINT32_MAX); checkMetrics(n);
			reset(0);
			CHECK(keycore::hotp(hash,seed,sizeof(seed),0,6,code) && code==expected); checkMetrics(0);
		}
		std::cout<<"OTP allocation sites "<<count<<" PASS\n";
	}
}
// 照合鍵・タグ出力は失敗時に消去され、次の正常実行で再生成できることを検査する。
template<class Operation> void checkOutput(Operation operation){
	keycore::SecretBuffer<32> out;
	reset(0); CHECK(operation(out)); const auto count=calls; checkMetrics(0); CHECK(count>0);
	std::array<std::uint8_t,32> expected{}; std::copy_n(out.data(),out.size(),expected.begin());
	for(unsigned n=1;n<=count;++n){
		std::fill_n(out.data(),out.size(),0xa5);
		reset(n); CHECK(!operation(out)); checkMetrics(n);
		CHECK(std::all_of(out.data(),out.data()+out.size(),[](std::uint8_t b){ return b==0; }));
		reset(0); CHECK(operation(out)); checkMetrics(0); CHECK(std::equal(expected.begin(),expected.end(),out.data()));
	}
	std::cout<<"inventory allocation sites "<<count<<" PASS\n";
}
void testInventory(){
	keycore::SecretBuffer<32> key;
	std::fill_n(key.data(),key.size(),1);
	std::array<std::uint8_t,16> vault{}; vault.fill(2);
	std::array<std::uint8_t,32> device{}; device.fill(3);
	const std::uint8_t rp[]={'t','e','s','t'},credential[]={4,5},user[]={6};
	checkOutput([&](keycore::SecretBuffer<32>& out){ return keycore::deriveInventoryBindingKey(out,key,vault); });
	checkOutput([&](keycore::SecretBuffer<32>& out){ return keycore::inventoryBindingKeyCheck(out,key); });
	checkOutput([&](keycore::SecretBuffer<32>& out){ return keycore::inventoryBindingTag(out,key,device,rp,sizeof(rp),credential,sizeof(credential),user,sizeof(user)); });
}
// 多倍長整数の拡張に失敗しても元の数値が保たれ、再試行できることを確認する。
void testMpi(){
	mbedtls_mpi value;
	mbedtls_mpi_init(&value);
	reset(0); CHECK(mbedtls_mpi_lset(&value,42)==0);
	reset(1); CHECK(mbedtls_mpi_grow(&value,8)==MBEDTLS_ERR_MPI_ALLOC_FAILED); checkMetrics(1); CHECK(mbedtls_mpi_cmp_int(&value,42)==0);
	reset(0); CHECK(mbedtls_mpi_grow(&value,8)==0); checkMetrics(0); CHECK(mbedtls_mpi_cmp_int(&value,42)==0);
	mbedtls_mpi_free(&value);
	std::cout<<"MPI grow allocation PASS\n";
}
int main(){ testOtp(); testInventory(); testMpi(); }

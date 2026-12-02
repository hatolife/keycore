#include <secret_buffer.hpp>
#include <algorithm>
#include <array>
#include <cstdlib>
#include <iostream>
#include <new>
#include <type_traits>
using namespace keycore;
#define CHECK(x) do { if(!(x)){ std::cerr<<__LINE__<<": "<<#x<<'\n'; std::exit(1); } }while(false)
using Buffer=SecretBuffer<32>;
static_assert(!std::is_copy_constructible<Buffer>::value && !std::is_move_constructible<Buffer>::value,"secret must not be copied or moved");
static_assert(!std::is_copy_assignable<Buffer>::value && !std::is_move_assignable<Buffer>::value,"secret must not be assigned");
// 最適化後の消去経路を逆アセンブルで確認するための独立した関数。
extern "C" __attribute__((noinline)) void destroy_secret(Buffer* buffer){ buffer->~Buffer(); }
void testBuffer(){
	alignas(Buffer) unsigned char storage[sizeof(Buffer)];
	auto* p=new(storage) Buffer();
	for(std::size_t i=0;i<p->size();++i){ CHECK(p->data()[i]==0); }
	std::fill_n(p->data(),p->size(),0xab); p->clear();
	for(std::size_t i=0;i<p->size();++i){ CHECK(p->data()[i]==0); }
	std::fill_n(p->data(),p->size(),0x5a); destroy_secret(p);
	// オブジェクト寿命終了後は元のunsigned char配列だけを検査する。
	for(auto v:storage){ CHECK(v==0); }
}
int main(){ testBuffer(); std::cout<<"secret buffer tests PASS\n"; }

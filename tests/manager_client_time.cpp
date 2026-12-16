#include "../keycore/auth/transport/manager_client_time.hpp"
#include <cstdlib>
#include <iostream>
#define CHECK(x) do{ if(!(x)){ std::cerr<<__LINE__<<": "<<#x<<'\n'; std::exit(1); } }while(false)
int main(){
	keycore::ManagerClientTime time;
	const std::uint64_t epoch=1800000000,at=0xffffffffull-10;
	CHECK(!time.current(1,at,epoch));
	CHECK(!time.bind(0,epoch,5,at,epoch) && !time.bind(1,epoch,0,at,epoch) && !time.bind(1,epoch,301,at,epoch));
	CHECK(!time.bind(1,UINT64_MAX,2,at,UINT64_MAX) && !time.bind(1,epoch,5,at,0));
	CHECK(!time.bind(1,epoch,5,at,epoch+2) && !time.bind(1,epoch,5,at,epoch-1));
	CHECK(time.bind(1,epoch,5,at,epoch));
	CHECK(time.current(1,at+500,epoch+1)==1 && time.current(1,at+1001,epoch+1)==1);
	CHECK(!time.current(1,at+1002,epoch) && !time.current(1,at+1003,epoch+1));
	CHECK(!time.bind(1,epoch+1,5,at+1100,epoch+1));
	CHECK(!time.bind(2,epoch,5,at+1100,epoch));
	CHECK(time.bind(2,epoch+1,5,at+1100,epoch+1));
	CHECK(!time.current(2,at+1099,epoch+1));
	CHECK(time.bind(3,epoch+1,5,at+1200,epoch+1));
	CHECK(!time.current(3,at+2201,epoch+1)); // TLS時計の停止
	CHECK(time.bind(4,epoch+2,5,at+2300,epoch+2));
	CHECK(!time.current(4,at+2301,epoch+4)); // 急進
	CHECK(time.bind(5,epoch+2,5,at+2400,epoch+2));
	CHECK(time.current(5,at+7399,epoch+6)==5);
	CHECK(!time.current(5,at+7400,epoch+6)); // 単調時計での期限
	CHECK(time.bind(6,epoch+7,5,at+7500,epoch+7));
	CHECK(!time.current(6,at+12200,epoch+12)); // UTC側の期限
	CHECK(time.bind(7,epoch+12,5,at+12300,epoch+12));
	CHECK(!time.current(8,at+12300,epoch+12) && !time.current(7,at+12300,epoch+12));
	CHECK(time.bind(8,epoch+12,5,at+12300,epoch+12));
	time.revoke(); CHECK(!time.current(8,at+12300,epoch+12));
	std::cout<<"manager Paired verified time / expiry / rollback PASS\n";
}

#include "runtime.hpp"
#include <mod_tap.hpp>
#include <cstdlib>
#include <iostream>
using namespace ss44;
using namespace keycore;
#define CHECK(x) do { if(!(x)){ std::cerr<<__LINE__<<": "<<#x<<'\n'; std::exit(1); } }while(false)
struct MatrixFixture {
	bool raw[Rows][Cols]{};
	std::size_t row=0;
	template<class Device> void scan(Device& device,std::uint32_t t){ device.scan(t,5,[&](std::size_t r){ row=r; },[&](std::size_t c){ return raw[row][c]; },[](std::size_t){}); }
};
void testBoard(){
	CHECK(KeyCount==44 && MatrixMap[22]==Absent && MatrixMap[23]==Absent);
	for(std::size_t i=0;i<KeysPerSide;++i){ CHECK(MatrixMap[i]==i); }
	std::array<Action,KeyCount*Layers> map{};
	map[0]=layerTap(4,1); map[5]=key(8); map[43]=key(5); map[KeyCount+43]=key(6);
	Master master(map,175,10,30); Slave slave; MatrixFixture left,right;
	left.raw[0][0]=true; left.scan(master,0); left.scan(master,5);
	right.raw[3][3]=true; right.raw[3][5]=true; right.scan(slave,6); right.scan(slave,11);
	Frame req,resp; CHECK(master.poll(11,req)); CHECK(slave.respond(req,resp)); CHECK(resp.keys[21]);
	Frame parsed; CHECK(Frame::decode(resp.encode(),parsed)); CHECK(master.receive(parsed,12)); CHECK(master.report().keys[0]==6);
	left.raw[0][0]=false; left.scan(master,13); left.scan(master,18); CHECK(master.report().keys[0]==6);
	master.tick(42); CHECK(master.report()==Report{});
	left.raw[0][5]=true; left.scan(master,43); left.scan(master,48); CHECK(master.report().keys[0]==8);
	left.raw[0][5]=false; left.scan(master,49); left.scan(master,54); CHECK(master.report()==Report{});
}
int main(){ testBoard(); std::cout<<"SS44 host integration PASS\n"; }

#include <cstdlib>
#include <cstdint>
#include <array>
#include <vector>
#include <iostream>
#include "../auth/presence.h"
extern "C" { uint8_t ITF_HID_KB=1; void keycore_keyboard_task(void); }
static std::uint32_t now=0;
static bool raw[5]={true,true,true,true,true}, mounted=true, ready=true;
static std::vector<std::array<uint8_t,2>> reports;
#define CHECK(x) do { if(!(x)){ std::cerr<<__LINE__<<": "<<#x<<'\n'; std::exit(1); } }while(false)
void gpio_init(unsigned p){ CHECK(p>=2 && p<=4); }
void gpio_set_dir(unsigned,bool b){ CHECK(!b); }
void gpio_pull_up(unsigned){}
bool gpio_get(unsigned p){ return raw[p]; }
std::uint32_t get_absolute_time(){ return now; }
bool tud_mounted(){ return mounted; }
bool tud_suspended(){ return false; }
bool tud_hid_n_ready(uint8_t i){ CHECK(i==1); return ready; }
bool tud_hid_n_keyboard_report(uint8_t i,uint8_t id,uint8_t mods,const uint8_t* keys){ CHECK(i==1 && id==0); reports.push_back({mods,keys[0]}); return true; }
void tick(unsigned t){ now=t; keycore_keyboard_task(); }
int main(){
	keycore_presence_t p{}; CHECK(!keycore_presence_step(&p,true,0)); CHECK(!keycore_presence_step(&p,true,100)); CHECK(!keycore_presence_step(&p,false,101)); CHECK(!keycore_presence_step(&p,false,121)); CHECK(!keycore_presence_step(&p,true,122)); CHECK(!keycore_presence_step(&p,true,142)); CHECK(!keycore_presence_step(&p,false,143)); CHECK(keycore_presence_step(&p,false,163));
	tick(0); CHECK(reports.size()==1 && reports.back()[1]==0); ready=false;
	raw[4]=false; tick(10); tick(15); raw[4]=true; tick(20); tick(25); CHECK(reports.size()==1);
	ready=true; tick(26); tick(27); CHECK(reports.size()==3 && reports[1][1]==6 && reports[2][1]==0);
	mounted=false; tick(30); raw[4]=false; tick(35); tick(40); raw[4]=true; tick(45); tick(50); mounted=true; tick(55); CHECK(reports.size()==4 && reports.back()[1]==0);
	std::cout<<"composite tests PASS\n";
}

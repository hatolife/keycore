#include <cstdint>
namespace {
std::uint32_t generation=0;
bool suspended=false;
}
extern "C" std::uint32_t keycore_usb_generation(void){ return generation; }
bool tud_mounted(){ return true; }
bool tud_suspended(){ return suspended; }
extern "C" void keycore_test_usb_online(void){ ++generation; suspended=false; }
extern "C" void keycore_test_usb_reset(void){ ++generation; }
extern "C" void keycore_test_usb_suspend(void){ ++generation; suspended=true; }

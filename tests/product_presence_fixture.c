#ifdef KEYCORE_TEST_INTEGRATED
#include <physical_presence_bridge.h>
extern void keycore_test_usb_online(void);
extern void keycore_test_usb_reset(void);
extern void keycore_test_usb_suspend(void);
#else
#include <presence.h>
#endif
#include <assert.h>
#include <stdio.h>
static struct { bool up_btn_present; uint32_t up_btn; } phy_data;
static bool req_button_pending=false;
static volatile bool cancel_button=false;
static uint32_t now, start, led=7;
static unsigned scenario, terminal, requested, nested;
static bool reenter;
enum { SIGNAL_USER_PRESENCE_REQUEST=1, SIGNAL_USER_PRESENCE_COMPLETED, SIGNAL_USER_PRESENCE_TIMEOUT, SIGNAL_USER_PRESENCE_CANCELLED, MODE_BUTTON=42 };
typedef struct { uint32_t timeout; } signal_user_presence_request_data_t;
static uint32_t board_millis(void){ return now; }
static uint32_t led_get_mode(void){ return led; }
static void led_set_mode(uint32_t mode){ led=mode; }
static void signal_emit(unsigned event){ assert(!terminal); terminal=event; }
static void signal_emit_param(unsigned event,signal_user_presence_request_data_t* data){ assert(event==SIGNAL_USER_PRESENCE_REQUEST && !requested); requested=data->timeout; }
int button_wait(void);
static void execute_tasks(void){
	assert(req_button_pending && led==MODE_BUTTON);
	if(reenter){ reenter=false; assert(button_wait()==2); ++nested; }
	now+=2;
	if(scenario==3 && now-start>=40){ cancel_button=true; }
#ifdef KEYCORE_TEST_INTEGRATED
	if(scenario==5 && now-start==40){ keycore_test_usb_reset(); }
	if(scenario==6 && now-start==40){ keycore_test_usb_suspend(); }
#endif
}
#ifdef KEYCORE_TEST_PICO2
static bool locked;
static unsigned samples;
static bool multicore_lockout_start_timeout_us(unsigned us){
	assert(!locked && us==1000);
	locked=scenario!=7; return locked;
}
static bool multicore_lockout_end_timeout_us(unsigned us){
	assert(locked && us==1000); locked=false; return true;
}
#define panic(message) assert(!(message))
#endif
static bool picok_board_button_read(void){
#ifdef KEYCORE_TEST_PICO2
	assert(locked); ++samples;
#endif
	const uint32_t t=now-start;
	switch(scenario){
	case 0: case 5: case 6: return t>=30 && t<60;
	case 1: return t<30;
	case 2: return t<30 || (t>=60 && t<90);
	case 4: return t>=30 && t<40;
	default: return false;
	}
}
/* PRODUCT_BUTTON_WAIT */
static void run(unsigned mode,uint32_t origin,uint32_t seconds,int result,unsigned signal){
#ifdef KEYCORE_TEST_INTEGRATED
	keycore_test_usb_online();
#endif
	scenario=mode; start=now=origin; terminal=requested=nested=0; reenter=true; cancel_button=false;
	phy_data.up_btn_present=seconds!=0; phy_data.up_btn=seconds;
	assert(button_wait()==result && terminal==signal && !req_button_pending && led==7 && nested==1);
	assert(requested==(seconds?seconds:30));
	if(result==0){ assert(now-start>=80); }
	if(result==1){ assert(now-start>=requested*1000); }
}
int main(void){
#ifdef KEYCORE_TEST_PICO2
	run(7,0,1,2,SIGNAL_USER_PRESENCE_CANCELLED);
	assert(!samples && !locked);
#endif
	run(0,0,0,0,SIGNAL_USER_PRESENCE_COMPLETED);
#ifdef KEYCORE_TEST_PICO2
	assert(samples && !locked);
#endif
	run(1,0,1,1,SIGNAL_USER_PRESENCE_TIMEOUT);
	run(2,UINT32_MAX-50,1,0,SIGNAL_USER_PRESENCE_COMPLETED);
	run(3,0,1,2,SIGNAL_USER_PRESENCE_CANCELLED);
	run(4,0,1,1,SIGNAL_USER_PRESENCE_TIMEOUT);
#ifdef KEYCORE_TEST_INTEGRATED
	run(5,0,1,2,SIGNAL_USER_PRESENCE_CANCELLED);
	run(6,0,1,2,SIGNAL_USER_PRESENCE_CANCELLED);
	run(0,0,1,0,SIGNAL_USER_PRESENCE_COMPLETED);
	puts("Product integrated button_wait: 8 scenarios PASS");
#else
	puts("Product button_wait: 5 scenarios PASS");
#endif
	return 0;
}

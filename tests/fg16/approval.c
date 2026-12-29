#include <assert.h>
#include <physical_presence_bridge.h>
static struct { bool up_btn_present; uint32_t up_btn; } phy_data;
static bool req_button_pending=false;
static volatile bool cancel_button=false;
static uint32_t led=7,terminal=0;
enum { SIGNAL_USER_PRESENCE_REQUEST=1, SIGNAL_USER_PRESENCE_COMPLETED, SIGNAL_USER_PRESENCE_TIMEOUT, SIGNAL_USER_PRESENCE_CANCELLED, MODE_BUTTON=42 };
typedef struct { uint32_t timeout; } signal_user_presence_request_data_t;
extern uint32_t board_millis(void);
extern bool scan_board(void);
static uint32_t led_get_mode(void){ return led; }
static void led_set_mode(uint32_t mode){ led=mode; }
static void signal_emit(unsigned event){ assert(!terminal); terminal=event; }
static void signal_emit_param(unsigned event,signal_user_presence_request_data_t* data){
	assert(event==SIGNAL_USER_PRESENCE_REQUEST && data->timeout==30);
}
int button_wait(void);
static void execute_tasks(void){
	assert(req_button_pending && led==MODE_BUTTON && button_wait()==2);
	if(!scan_board()){ cancel_button=true; }
}
#include "button_wait.inc"
void verify_button(int expected){
	terminal=0;
	assert(button_wait()==expected && led==7 && !req_button_pending);
	assert(terminal==(unsigned)expected+2);
}

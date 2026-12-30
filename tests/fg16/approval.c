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

#ifdef KEYCORE_FG16_RAM_EVALUATION
#include <stddef.h>
extern uint8_t ITF_HID_KB;
typedef uint8_t hid_report_type_t;
enum { ITF_HID_CONFIG=2, HID_REPORT_TYPE_FEATURE=3, HID_REPORT_TYPE_INPUT=1, WRITE_PENDING=1 };
static uint8_t ITF_HID_CTAP;
static struct { uint16_t len; } msg_packet;
static struct { uint16_t r_ptr,w_ptr; } hid_tx[3];
static uint16_t send_buffer_size[3],last_write_result[3];
static bool busy,pending,keycore_hid_assembled,keycore_hid_borrowed;
static bool is_busy(void){ return busy; }
static bool is_req_button_pending(void){ return req_button_pending; }
static bool keycore_apdu_response_pending(void){ return pending; }
#include "hid.inc"

void ctap_state(unsigned state){
	ITF_HID_CTAP=state==1 ? 255 : 0;
	busy=state==2;
	req_button_pending=state==3;
	msg_packet.len=state==4;
	keycore_hid_assembled=state==5;
	keycore_hid_borrowed=state==6;
	pending=state==7;
	send_buffer_size[0]=state==8;
	last_write_result[0]=state==9 ? WRITE_PENDING : 0;
	hid_tx[0].w_ptr=state==10;
	assert(keycore_fg16_ctap_idle()==(state==0));
}
#endif

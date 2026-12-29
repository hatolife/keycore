#include <tusb.h>

// TinyUSBのHIDサンプル用IDを隔離試験だけで使用する。
static const tusb_desc_device_t device={
	.bLength=sizeof(tusb_desc_device_t),.bDescriptorType=TUSB_DESC_DEVICE,.bcdUSB=0x0200,
	.bMaxPacketSize0=CFG_TUD_ENDPOINT0_SIZE,.idVendor=0xcafe,.idProduct=0x4004,
	.bcdDevice=0x0100,.iProduct=1,.bNumConfigurations=1
};
static const uint8_t report[]={TUD_HID_REPORT_DESC_KEYBOARD()};
static const uint8_t config[]={
	TUD_CONFIG_DESCRIPTOR(1,1,0,TUD_CONFIG_DESC_LEN+TUD_HID_DESC_LEN,0,100),
	TUD_HID_DESCRIPTOR(0,0,HID_ITF_PROTOCOL_KEYBOARD,sizeof(report),0x81,8,1)
};
uint8_t const* tud_descriptor_device_cb(void){ return (uint8_t const*)&device; }
uint8_t const* tud_descriptor_configuration_cb(uint8_t index){ return index?NULL:config; }
uint8_t const* tud_hid_descriptor_report_cb(uint8_t instance){ return instance?NULL:report; }
uint16_t const* tud_descriptor_string_cb(uint8_t index,uint16_t langid){
	static const char name[]="KeyCore SSS44 Left Test";
	static const uint16_t language[]={0x0304,0x0409};
	static uint16_t text[sizeof(name)];
	(void)langid;
	if(!index){ return language; }
	if(index!=1){ return NULL; }
	text[0]=(TUSB_DESC_STRING<<8)|sizeof(text);
	for(size_t i=1;i<sizeof(name);++i){ text[i]=name[i-1]; }
	return text;
}

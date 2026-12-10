#pragma once
#include <stdbool.h>
#include <stdint.h>

enum { TUSB_DESC_INTERFACE = 4, TUSB_CLASS_VENDOR_SPECIFIC = 0xff };
enum { CONTROL_STAGE_SETUP = 1, CONTROL_STAGE_DATA, CONTROL_STAGE_ACK };
typedef struct {
	uint8_t bLength, bDescriptorType, bInterfaceNumber, bAlternateSetting, bNumEndpoints;
	uint8_t bInterfaceClass, bInterfaceSubClass, bInterfaceProtocol, iInterface;
} tusb_desc_interface_t;
typedef struct {
	uint8_t bmRequestType, bRequest;
	uint16_t wValue, wIndex, wLength;
} tusb_control_request_t;
bool tud_control_status(uint8_t, tusb_control_request_t const *);

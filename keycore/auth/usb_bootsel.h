#ifndef KEYCORE_USB_BOOTSEL_H
#define KEYCORE_USB_BOOTSEL_H

#include "pico/usb_reset_interface.h"
#include "tusb.h"

#define KEYCORE_USB_BOOTSEL_DESC_LEN 9
#define KEYCORE_USB_BOOTSEL_DESCRIPTOR(itf) \
	KEYCORE_USB_BOOTSEL_DESC_LEN, TUSB_DESC_INTERFACE, itf, 0, 0, \
	TUSB_CLASS_VENDOR_SPECIFIC, RESET_INTERFACE_SUBCLASS, RESET_INTERFACE_PROTOCOL, 0

extern uint8_t keycore_usb_bootsel_itf;
bool keycore_usb_bootsel_flash_idle(void);
bool keycore_usb_bootsel_ready(void);
void keycore_usb_bootsel_reboot(void);

#endif

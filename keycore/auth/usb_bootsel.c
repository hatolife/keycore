#include "usb_bootsel.h"
#include "device/usbd_pvt.h"

uint8_t keycore_usb_bootsel_itf = UINT8_MAX;
static bool configured;
static bool pending;

static void bootsel_init(void) {
	configured = false;
	pending = false;
}

static void bootsel_reset(uint8_t rhport) {
	(void)rhport;
	bootsel_init();
}

static uint16_t bootsel_open(uint8_t rhport, tusb_desc_interface_t const *desc, uint16_t max_len) {
	(void)rhport;
	if (max_len < KEYCORE_USB_BOOTSEL_DESC_LEN || desc->bLength != KEYCORE_USB_BOOTSEL_DESC_LEN ||
	    desc->bInterfaceNumber != keycore_usb_bootsel_itf || desc->bAlternateSetting || desc->bNumEndpoints ||
	    desc->bInterfaceClass != TUSB_CLASS_VENDOR_SPECIFIC ||
	    desc->bInterfaceSubClass != RESET_INTERFACE_SUBCLASS || desc->bInterfaceProtocol != RESET_INTERFACE_PROTOCOL) {
		return 0;
	}
	configured = true;
	return KEYCORE_USB_BOOTSEL_DESC_LEN;
}

static bool bootsel_control(uint8_t rhport, uint8_t stage, tusb_control_request_t const *request) {
	if (stage == CONTROL_STAGE_SETUP) {
		pending = false;
	}
	// picotool reboot -u -fのクラス要求だけを処理する。ホストからのROMオプションは受け付けない。
	if (!configured || request->bmRequestType != 0x21 || request->wIndex != keycore_usb_bootsel_itf ||
	    request->bRequest != RESET_REQUEST_BOOTSEL || request->wLength || request->wValue) {
		return false;
	}
	if (stage == CONTROL_STAGE_SETUP) {
		pending = keycore_usb_bootsel_ready() && tud_control_status(rhport, request);
		return pending;
	}
	if (stage == CONTROL_STAGE_ACK && pending) {
		pending = false;
		if (keycore_usb_bootsel_ready()) {
			keycore_usb_bootsel_reboot();
		}
		return true;
	}
	return false;
}

usbd_class_driver_t const *usbd_app_driver_get_cb(uint8_t *driver_count) {
	static const usbd_class_driver_t driver = {
		.name = "BOOTSEL",
		.init = bootsel_init,
		.reset = bootsel_reset,
		.open = bootsel_open,
		.control_xfer_cb = bootsel_control,
	};
	*driver_count = 1;
	return &driver;
}

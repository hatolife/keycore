#include <assert.h>
#include "usb_bootsel.h"
#include "device/usbd_pvt.h"

static bool ready = true, status_ok = true;
static unsigned status_calls, reboot_calls;

bool keycore_usb_bootsel_ready(void) { return ready; }
void keycore_usb_bootsel_reboot(void) { ++reboot_calls; }
bool tud_control_status(uint8_t rhport, tusb_control_request_t const *request) {
	assert(rhport == 0 && request->wIndex == keycore_usb_bootsel_itf);
	++status_calls;
	return status_ok;
}

int main(void) {
	uint8_t count = 0;
	usbd_class_driver_t const *driver = usbd_app_driver_get_cb(&count);
	assert(count == 1);
	keycore_usb_bootsel_itf = 3;
	tusb_desc_interface_t descriptor = { KEYCORE_USB_BOOTSEL_DESCRIPTOR(3) };
	tusb_control_request_t command = { 0x21, 1, 0, 3, 0 };
	driver->init();
	assert(!driver->control_xfer_cb(0, CONTROL_STAGE_SETUP, &command));
	assert(!driver->open(0, &descriptor, sizeof(descriptor) - 1));
	descriptor.bNumEndpoints = 1;
	assert(!driver->open(0, &descriptor, sizeof(descriptor)));
	descriptor.bNumEndpoints = 0;
	assert(driver->open(0, &descriptor, sizeof(descriptor)) == 9);
	const tusb_control_request_t invalid[] = {
		{ 0xa1, 1, 0, 3, 0 }, { 0x41, 1, 0, 3, 0 }, { 0x21, 1, 0, 2, 0 },
		{ 0x21, 1, 0, 0x103, 0 }, { 0x21, 2, 0, 3, 0 },
		{ 0x21, 1, 1, 3, 0 }, { 0x21, 1, 0, 3, 1 },
	};
	for (unsigned i = 0; i < sizeof(invalid) / sizeof(invalid[0]); ++i) {
		assert(!driver->control_xfer_cb(0, CONTROL_STAGE_SETUP, &invalid[i]));
	}
	ready = false;
	assert(!driver->control_xfer_cb(0, CONTROL_STAGE_SETUP, &command));
	assert(status_calls == 0 && reboot_calls == 0);
	ready = true;
	status_ok = false;
	assert(!driver->control_xfer_cb(0, CONTROL_STAGE_SETUP, &command));
	assert(!driver->control_xfer_cb(0, CONTROL_STAGE_ACK, &command));
	status_ok = true;
	assert(driver->control_xfer_cb(0, CONTROL_STAGE_SETUP, &command));
	driver->reset(0);
	assert(!driver->control_xfer_cb(0, CONTROL_STAGE_ACK, &command));
	assert(driver->open(0, &descriptor, sizeof(descriptor)) == 9);
	assert(driver->control_xfer_cb(0, CONTROL_STAGE_SETUP, &command));
	ready = false;
	assert(driver->control_xfer_cb(0, CONTROL_STAGE_ACK, &command));
	assert(reboot_calls == 0);
	ready = true;
	assert(driver->control_xfer_cb(0, CONTROL_STAGE_SETUP, &command));
	assert(reboot_calls == 0);
	assert(driver->control_xfer_cb(0, CONTROL_STAGE_ACK, &command));
	assert(!driver->control_xfer_cb(0, CONTROL_STAGE_ACK, &command));
	assert(reboot_calls == 1);
}

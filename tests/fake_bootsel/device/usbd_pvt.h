#pragma once
#include "tusb.h"

typedef struct {
	char const *name;
	void (*init)(void);
	void (*reset)(uint8_t);
	uint16_t (*open)(uint8_t, tusb_desc_interface_t const *, uint16_t);
	bool (*control_xfer_cb)(uint8_t, uint8_t, tusb_control_request_t const *);
} usbd_class_driver_t;
usbd_class_driver_t const *usbd_app_driver_get_cb(uint8_t *);

#!/usr/bin/env python3
"""固定版TinyUSBを別ディレクトリへ複製して保存完了通知を追加する。"""
import argparse
import hashlib
from pathlib import Path
import shutil
import sys

BLOBS = {
	'src/device/dcd.h': '789552d47a3ec5acc503cde35c4095637de388c2',
	'src/device/usbd.c': '2a6081673caf48c095119b57558e9924c2e9a255',
	'src/device/usbd_control.c': 'c9700fd9dbd379d43e8a7b3e870aa9338d6b7932',
	'src/portable/raspberrypi/rp2040/dcd_rp2040.c': 'af08b549dcc50d6fe96f0b754ccf74cd0be7280d',
}


def blob(raw):
	return hashlib.sha1(b'blob '+str(len(raw)).encode('ascii')+b'\0'+raw).hexdigest()


def replace_once(text, old, new):
	if text.count(old) != 1:
		raise ValueError('unexpected TinyUSB anchor: '+old)
	return text.replace(old,new,1)


def stage(source, destination):
	# 元の作業ツリーや既存の出力先を変更しない。
	source, destination = source.resolve(), destination.resolve()
	if destination.exists() or destination == source or source in destination.parents:
		raise ValueError('destination must be a new directory outside the source')
	files = {}
	for name, expected in BLOBS.items():
		raw = (source/name).read_bytes()
		if blob(raw) != expected:
			raise ValueError('unexpected TinyUSB blob: '+name)
		files[name] = raw.decode('utf-8')
	dcd = replace_once(files['src/device/dcd.h'], '  uint8_t event_id;\n', '  uint8_t event_id;\n  uint32_t keycore_generation, keycore_setup;\n')
	usbd = replace_once(files['src/device/usbd.c'], '#include "device/dcd.h"\n', '#include "device/dcd.h"\n#include "usb_save_hooks.h"\n')
	usbd = replace_once(usbd, '  TU_ASSERT(osal_queue_send(_usbd_q, event, in_isr));', '''  dcd_event_t stamped = *event;
  if (event->event_id == DCD_EVENT_XFER_COMPLETE) {
    keycore_usb_save_traffic(event->xfer_complete.ep_addr == 0 || event->xfer_complete.ep_addr == 0x80);
  }
  keycore_usb_stamp_event(event->event_id == DCD_EVENT_SETUP_RECEIVED,
    event->event_id == DCD_EVENT_BUS_RESET || event->event_id == DCD_EVENT_UNPLUGGED ||
    event->event_id == DCD_EVENT_SUSPEND || event->event_id == DCD_EVENT_RESUME,
    &stamped.keycore_generation, &stamped.keycore_setup);
  TU_ASSERT(osal_queue_send(_usbd_q, &stamped, in_isr));''')
	usbd = replace_once(usbd, '        // Process control request\n', '''        keycore_usb_setup_event(event.keycore_generation, event.keycore_setup,
          event.setup_received.bmRequestType, event.setup_received.bRequest,
          event.setup_received.wValue, event.setup_received.wIndex, event.setup_received.wLength);
        // Process control request
''')
	usbd = replace_once(usbd, '        if (0 == epnum) {\n          usbd_control_xfer_cb(', '''        if (0 == epnum) {
          keycore_usb_transfer_event(event.keycore_generation, event.keycore_setup, ep_addr,
            event.xfer_complete.result == XFER_RESULT_SUCCESS, event.xfer_complete.len);
          usbd_control_xfer_cb(''')
	# 変更前の検査をすべて終えてから複製・書込みを開始する。
	shutil.copytree(source,destination,ignore=shutil.ignore_patterns('.git'))
	for name, expected in BLOBS.items():
		if blob((destination/name).read_bytes()) != expected:
			raise ValueError('staged source changed: '+name)
	(destination/'src/device/dcd.h').write_bytes(dcd.encode('utf-8'))
	(destination/'src/device/usbd.c').write_bytes(usbd.encode('utf-8'))


def main():
	p = argparse.ArgumentParser(description=__doc__)
	p.add_argument('source',type=Path)
	p.add_argument('destination',type=Path)
	a = p.parse_args()
	try:
		stage(a.source,a.destination)
	except (OSError,ValueError) as error:
		print(error,file=sys.stderr)
		return 1
	return 0


if __name__ == '__main__':
	sys.exit(main())

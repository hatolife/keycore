#!/usr/bin/env python3
"""固定版TinyUSBのNCM世代通知を別の作業ツリーへ追加する。"""
import argparse
import hashlib
from pathlib import Path
import shutil
import sys

PATH = 'src/class/net/ncm_device.c'
BLOB = '4e6088340a21064f8c71d4f1a97939a9d3c0f580'


def blob(raw):
	return hashlib.sha1(b'blob '+str(len(raw)).encode('ascii')+b'\0'+raw).hexdigest()


def replace_once(text, old, new):
	if text.count(old) != 1:
		raise ValueError('unexpected TinyUSB NCM anchor: '+old)
	return text.replace(old,new,1)


def patch(raw):
	if blob(raw) != BLOB:
		raise ValueError('unexpected TinyUSB NCM blob')
	text = raw.decode('utf-8')
	text = replace_once(text, '#include "net_device.h"\n', '#include "net_device.h"\n\nextern void keycore_ncm_reset(void);\nextern void keycore_ncm_alternate(bool enabled);\n')
	text = replace_once(text, '  memset(&ncm_interface, 0, sizeof(ncm_interface));\n', '  memset(&ncm_interface, 0, sizeof(ncm_interface));\n  keycore_ncm_reset();\n')
	text = replace_once(text, '          ncm_interface.itf_data_alt = (uint8_t) request->wValue;\n', '          ncm_interface.itf_data_alt = (uint8_t) request->wValue;\n          keycore_ncm_alternate(ncm_interface.itf_data_alt == 1);\n')
	# WindowsのNTB検査に対応する上流修正（TinyUSB #3914）をバックポートする。
	# 固定版の送信アライメントは既に4であり、宣言もこれに合わせる。
	text = replace_once(text, '  .wNdbInDivisor            = 1,', '  .wNdbInDivisor            = 4,')
	text = replace_once(text, '  .wNdbOutDivisor           = 1,', '  .wNdbOutDivisor           = 4,')
	return text.encode('utf-8')


def stage(source, destination):
	source, destination = source.resolve(), destination.resolve()
	if destination.exists() or destination == source or source in destination.parents:
		raise ValueError('destination must be a new directory outside the source')
	modified = patch((source/PATH).read_bytes())
	shutil.copytree(source,destination,ignore=shutil.ignore_patterns('.git'))
	if blob((destination/PATH).read_bytes()) != BLOB:
		raise ValueError('staged NCM source changed')
	(destination/PATH).write_bytes(modified)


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

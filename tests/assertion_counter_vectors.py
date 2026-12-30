"""署名カウンターの試験用個体と、C++から独立した版別の照合値。"""
import sys
from device_keys_vectors import fixture, le, mac


def tags(raw):
	device, key, root = raw[:16], raw[16:32], raw[64:96]
	identity = device + key + le(13)
	master = mac(b'KCR5\x01' + identity, root)
	object_id = 0x4b435343
	subkey = mac(master, b'KCK5\x01\x04\x0a' + device + le(object_id, 13) + b'\x01')
	header = b'KCSC\x01\x0a\0\0' + identity + le(object_id)
	return b''.join(mac(subkey, header + le(n)) for n in (1, 2, 3, 0xfffffffe, 0xffffffff))


if __name__ == '__main__':
	if sys.stdout.isatty():
		raise SystemExit('pipe test vectors directly to the host test')
	test = fixture()
	sys.stdout.buffer.write(tags(test) + test)

"""0092。C++の内部表現とは独立した固定の通信試験値を生成する。"""
from struct import pack
import sys


def identifier(value):
	return bytes([value]) + bytes(15)


def head(revision):
	return pack("<I", revision) + bytes([revision]) * 32


def packet(step, replace, token=0, state=0, status=0, revision=0, remaining=0):
	operation = 2 if replace else 1
	return b"".join((
		b"KCAR", bytes((1, step, operation, 3)), identifier(1), identifier(2),
		pack("<II", 3, 4), identifier(9), pack("<I", operation),
		head(1) + head(2) if replace else bytes(72), identifier(token),
		bytes((state, status, 0, 0)), head(revision), pack("<I", remaining),
	))


if __name__ == "__main__":
	for frame in (packet(1, False), packet(5, False, 0, 2, 1, 1, 5), packet(1, True),
			packet(2, True, 8), packet(3, True, 8), packet(4, True, 8),
			packet(5, True, 8, 2, 2, 2, 4), packet(5, True, 8, 2, 4, 1, 5),
			packet(5, True, 0, 2, 3, 3, 3)):
		if len(frame) != 200:
			raise ValueError("wrong anchor frame length")
		sys.stdout.buffer.write(frame)

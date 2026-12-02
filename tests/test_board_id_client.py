import struct
import sys
import unittest
from pathlib import Path
sys.path.insert(0,str(Path(__file__).resolve().parents[1]/'tools'))
from config_client import Client, ProtocolError


class Device:
	def __init__(self, board):
		self.board = board
		self.status = 0

	def __call__(self, request):
		r = bytearray(request)
		if r[1] == 4:
			if self.status:
				r[3] = self.status
			elif self.board is None:
				r[3] = 3
			else:
				struct.pack_into('<I',r,8,self.board)
		elif r[1] == 1:
			struct.pack_into('<HB',r,4,1,1)
		elif r[1] == 2:
			r[8] = 4
		return bytes(r)


class BoardTest(unittest.TestCase):
	def test_known(self):
		c = Client(Device(0x53533434))
		self.assertEqual(c.board_id(),0x53533434)
		self.assertEqual(struct.unpack_from('<I',c.dump(),8)[0],0x53533434)
		with self.assertRaisesRegex(ProtocolError,'mismatch'):
			c.dump(7)

	def test_legacy_and_errors(self):
		d = Device(None)
		c = Client(d)
		self.assertIsNone(c.board_id())
		with self.assertRaises(ProtocolError):
			c.dump()
		self.assertEqual(struct.unpack_from('<I',c.dump(7),8)[0],7)
		d.board = 0
		with self.assertRaises(ProtocolError):
			c.board_id()
		d.status = 4
		with self.assertRaisesRegex(ProtocolError,'denied'):
			c.board_id()


if __name__ == '__main__':
	unittest.main()

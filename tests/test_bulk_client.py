import struct
import sys
import unittest
import zlib
from pathlib import Path
sys.path.insert(0,str(Path(__file__).resolve().parents[1]/'tools'))
from config_client import Client, ProtocolError

BOARD = 0x53533434


def image(board=BOARD, actions=bytes((5,0,0,0,6,0,0,0,7,0,0,0))):
	data = struct.pack('<4sBBHI',b'KCKM',1,1,3,board)+actions
	return data+struct.pack('<I',zlib.crc32(data))


class Mock:
	def __init__(self):
		self.board = BOARD
		self.allowed = True
		self.live = image(actions=bytes((4,0,0,0,0,0,0,0,0,0,0,0)))
		self.staged = bytearray()
		self.ops = []
		self.fail = None
		self.lost_commit = False

	def __call__(self, p):
		op = p[1]
		self.ops.append(op)
		r = bytearray(p[:3])+bytearray(13)
		if op == 1:
			struct.pack_into('<HB',r,4,3,1)
			r[8:10] = bytes((self.allowed,1))
		elif op == 4:
			if self.board is None:
				r[3] = 3
			else:
				struct.pack_into('<I',r,8,self.board)
		elif op == 2:
			r[4:7] = p[4:7]
			key = p[4]+256*p[5]
			r[8:12] = self.live[12+4*key:16+4*key]
		elif op == 5:
			assert struct.unpack_from('<III',p,4) == (BOARD,28,0)
			self.staged.clear()
		elif op == 6:
			if self.fail == 6:
				r[3] = 4
			else:
				offset, = struct.unpack_from('<I',p,4)
				assert offset == len(self.staged)
				self.staged.extend(p[8:8+min(8,28-offset)])
		elif op == 7:
			self.live = bytes(self.staged)
			if self.lost_commit:
				raise OSError('lost response')
		elif op == 8:
			self.staged.clear()
		return bytes(r)


class BulkTest(unittest.TestCase):
	def test_success(self):
		d = Mock()
		Client(d).apply(image())
		self.assertEqual(d.live,image())
		self.assertEqual([o for o in d.ops if o>=5],[5,6,6,6,6,7])

	def test_preflight(self):
		d = Mock(); c = Client(d)
		for bad in (b'',image()[:-1],image(7),image(actions=bytes([1,0,0,0]*3))):
			with self.assertRaises(ProtocolError): c.apply(bad)
		d.board=None
		with self.assertRaises(ProtocolError): c.apply(image())
		d.board=BOARD; d.allowed=False
		with self.assertRaises(ProtocolError): c.apply(image())
		self.assertNotIn(5,d.ops)

	def test_abort_and_uncertain(self):
		d = Mock(); c = Client(d); original=d.live; d.fail=6
		with self.assertRaises(ProtocolError): c.apply(image())
		self.assertEqual(d.live,original)
		self.assertIn(8,d.ops)
		self.assertNotIn(7,d.ops)
		d = Mock(); d.lost_commit=True
		with self.assertRaisesRegex(ProtocolError,'uncertain'): Client(d).apply(image())
		self.assertEqual(d.ops.count(7),1)
		self.assertNotIn(8,d.ops)
		self.assertEqual(d.live,image())

	def test_uncertain_chunk_stops_communication(self):
		for mode in ('lost','sequence','reserved','status'):
			with self.subTest(mode=mode):
				d=Mock(); original=d.live
				def exchange(p):
					r=bytearray(d(p))
					if p[1]==6:
						if mode=='lost': raise OSError('lost response')
						if mode=='sequence': r[2]^=1
						if mode=='reserved': r[4]=1
						if mode=='status': r[3]=255
					return bytes(r)
				c=Client(exchange)
				with self.assertRaisesRegex(ProtocolError,'uncertain'): c.apply(image())
				self.assertEqual(d.live,original)
				self.assertEqual([o for o in d.ops if o>=5],[5,6])
				count=len(d.ops)
				with self.assertRaisesRegex(ProtocolError,'stopped'): c.info()
				self.assertEqual(len(d.ops),count)

	def test_uncertain_begin_and_commit_stop_communication(self):
		for op in (5,7):
			with self.subTest(op=op):
				d=Mock()
				def exchange(p):
					r=d(p)
					if p[1]==op: raise OSError('lost response')
					return r
				c=Client(exchange)
				with self.assertRaisesRegex(ProtocolError,'uncertain'): c.apply(image())
				self.assertEqual(d.ops.count(op),1)
				self.assertNotIn(8,d.ops)
				count=len(d.ops)
				with self.assertRaisesRegex(ProtocolError,'stopped'): c.apply(image())
				self.assertEqual(len(d.ops),count)


if __name__ == '__main__':
	unittest.main()

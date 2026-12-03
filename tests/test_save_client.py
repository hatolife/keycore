import struct
import unittest
from test_bulk_client import Mock, BOARD, image
from config_client import Client, ProtocolError, DeviceStatusError
from save_client import SaveClient, SaveUncertain


class Device(Mock):
	def __init__(self):
		super().__init__()
		self.receipt = 0
		self.state = 1
		self.lost = False
		self.bad = False
		self.unsupported = False

	def __call__(self, p):
		if p[1] not in (9,10):
			return super().__call__(p)
		self.ops.append(p[1])
		r = bytearray(p[:3])+bytearray(13)
		board, token, reserved = struct.unpack_from('<III',p,4)
		assert board == BOARD and not reserved
		if self.unsupported:
			r[3] = 3
			return bytes(r)
		if p[1] == 9:
			self.receipt = token
			if self.lost:
				raise OSError('lost response')
		if token != self.receipt:
			r[3] = 8
			return bytes(r)
		struct.pack_into('<II',r,4,board,token)
		r[12] = self.state
		if self.bad:
			r[8] ^= 1
		return bytes(r)


class SaveTest(unittest.TestCase):
	def setUp(self):
		self.d = Device()
		self.connected = True
		self.s = SaveClient(Client(self.d),lambda:self.connected)

	def request(self, token=1):
		return self.s.request(BOARD,token,self.d.live)

	def test_success(self):
		self.assertEqual(self.request(),'pending')
		self.assertEqual(self.s.status(),'pending')
		self.d.state=2
		self.assertEqual(self.s.status(),'saved')
		with self.assertRaises(ValueError): self.request()
		self.assertEqual(self.d.ops.count(9),1)

	def test_preflight(self):
		with self.assertRaises(ProtocolError): self.s.request(BOARD,1,image())
		self.d.allowed=False
		with self.assertRaises(ProtocolError): self.request()
		self.d.allowed=True; self.d.board=7
		with self.assertRaises(ProtocolError): self.request()
		self.assertNotIn(9,self.d.ops)

	def test_lost(self):
		self.d.lost=True
		with self.assertRaises(SaveUncertain): self.request()
		with self.assertRaises(SaveUncertain): self.request(2)
		self.assertEqual(self.s.status(),'pending')
		self.d.state=3
		self.assertEqual(self.s.status(),'unchanged')
		self.assertEqual(self.d.ops.count(9),1)

	def test_bad_and_disconnect(self):
		self.assertEqual(self.request(),'pending')
		self.d.bad=True
		with self.assertRaises(SaveUncertain): self.s.status()
		self.connected=False
		with self.assertRaises(SaveUncertain): self.s.status()
		self.assertEqual(self.d.ops.count(9),1)

	def test_error_and_unsupported(self):
		self.d.unsupported=True
		with self.assertRaises(DeviceStatusError): self.request()
		self.d.unsupported=False
		self.assertEqual(self.request(2),'pending')
		self.d.state=9
		self.assertEqual(self.s.status(),'storage-error')
		with self.assertRaises(SaveUncertain): self.request(3)
		self.assertEqual(self.d.ops.count(9),2)

	def test_commit_uncertain(self):
		self.assertEqual(self.request(),'pending')
		self.d.state=10
		self.assertEqual(self.s.status(),'commit-uncertain')
		with self.assertRaises(SaveUncertain): self.request(2)
		self.assertEqual(self.d.ops.count(9),1)

	def test_initial_commit_uncertain(self):
		self.d.state=10
		with self.assertRaises(SaveUncertain): self.request()
		with self.assertRaises(SaveUncertain): self.request(2)
		self.assertEqual(self.d.ops.count(9),1)


if __name__=='__main__':
	unittest.main()

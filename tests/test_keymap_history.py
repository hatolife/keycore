import json
from pathlib import Path
import struct
import sys
import unittest
import zlib

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / 'tools'))
from keymap_history import History

DATE = '2026-12-03T00:00:00Z'


def image(usage, board=7):
	b = struct.pack('<4sBBHI', b'KCKM', 1, 1, 2, board) + bytes([usage,0,0,0,5,0,0,0])
	return b + struct.pack('<I', zlib.crc32(b))


class HistoryTest(unittest.TestCase):
	def setUp(self):
		self.h = History(image(4), saved_at=DATE)

	def test_limit_and_protection(self):
		h = self.h
		for u in range(5,9):
			h.save(image(u), str(u), saved_at=DATE)
		h.protect(2, True)
		before = h.encode()
		for evict in (None,1,2,99):
			with self.assertRaises(ValueError):
				h.save(image(9), 'new', saved_at=DATE, evict=evict)
			self.assertEqual(h.encode(), before)
		self.assertEqual(h.save(image(4),'duplicate',saved_at=DATE),1)
		self.assertEqual(h.save(image(9),'new',saved_at=DATE,evict=3),6)
		self.assertEqual([i.id for i in h.items],[1,2,4,5,6])

	def test_restore_and_diff(self):
		h = self.h
		r = h.save(image(8),'test',saved_at=DATE)
		self.assertEqual(h.diff(1,r),[(0,0,bytes([4,0,0,0]),bytes([8,0,0,0]))])
		with self.assertRaises(ValueError):
			h.activate(r,image(4))
		self.assertEqual(h.active,1)
		h.activate(r,image(8)); h.activate(1,image(4)); h.activate(r,image(8))
		self.assertEqual(len(h.items),2)
		self.assertEqual(h.active,r)

	def test_invalid(self):
		h = self.h
		before = h.encode()
		for b in (image(8,8),image(1),image(8)[:-1],image(8)[:-1]+b'\x00'):
			with self.assertRaises(ValueError):
				h.save(b,'invalid',saved_at=DATE)
		with self.assertRaises(ValueError):
			h.save(image(8),'test',saved_at='2026-02-30T00:00:00Z')
		self.assertEqual(h.encode(),before)

	def test_roundtrip(self):
		h = self.h
		r = h.save(image(9),'試験','レイヤー変更',DATE)
		h.protect(r,True); h.activate(r,image(9))
		copy = History.decode(h.encode())
		self.assertEqual(copy.encode(),h.encode())
		self.assertEqual(copy.save(image(10),'new',saved_at=DATE),3)

	def test_decode_rejects(self):
		h = self.h
		h.save(image(8),'test',saved_at=DATE)
		for change in (lambda d:d.update(active=9),lambda d:d.update(next_id=2),lambda d:d.update(version=True),lambda d:d['items'][1].update(id=1),lambda d:d['items'][1].update(image=d['items'][0]['image']),lambda d:d['items'][0].update(pin='1234'),lambda d:d['items'][0].update(image='!'),lambda d:d['items'][0].update(protected=1)):
			d = json.loads(h.encode()); change(d)
			with self.assertRaises(ValueError):
				History.decode(json.dumps(d).encode())
		for b in (b'{"version":1,"version":1}', b'['*10000, b'x'*300000):
			with self.assertRaises(ValueError):
				History.decode(b)


if __name__ == '__main__':
	unittest.main()

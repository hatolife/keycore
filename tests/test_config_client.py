import struct
import sys
import unittest
import zlib
from pathlib import Path
sys.path.insert(0,str(Path(__file__).resolve().parents[1]/'tools'))
from config_client import Client,HidTransport,ProtocolError,devices


class Mock:
    def __init__(self):
        self.actions=[(4,0,0,0),(0,0,0,2)]
        self.allowed=True
        self.idle=True
        self.status=0
        self.writes=0
        self.corrupt=False

    def __call__(self,p):
        r=bytearray(p)
        if p[1]==1:
            struct.pack_into('<HB',r,4,1,2)
            r[8:10]=bytes((self.allowed,self.idle))
        elif p[1]==4:
            r[3]=3
        elif p[1]==2:
            r[8:12]=bytes(self.actions[p[6]])
        else:
            self.writes+=1
            r[3]=self.status
            if not self.status: self.actions[p[6]]=tuple(p[8:12])
        if self.corrupt: r[2]^=1
        return bytes(r)


class TestClient(unittest.TestCase):
    def test_client(self):
        mock=Mock(); c=Client(mock)
        self.assertEqual(c.info()['layers'],2)
        self.assertEqual(c.get(0,0),(4,0,0,0))
        self.assertEqual(c.set(0,0,(5,2,0,1)),(5,2,0,1))
        mock.allowed=False
        with self.assertRaises(ProtocolError): c.set(0,0,(6,0,0,0))
        mock.allowed=True; mock.idle=False
        with self.assertRaises(ProtocolError): c.set(0,0,(6,0,0,0))
        mock.idle=True
        with self.assertRaises(ProtocolError): c.set(1,0,(6,0,0,0))
        with self.assertRaises(ProtocolError): c.set(0,0,(6,0,0,3))
        self.assertEqual(mock.writes,1)
        mock.status=4
        with self.assertRaisesRegex(ProtocolError,'denied'): c.set(0,0,(6,0,0,0))
        self.assertEqual(mock.writes,2)
        b=c.dump(7)
        self.assertEqual(b[:12],struct.pack('<4sBBHI',b'KCKM',1,2,1,7))
        self.assertEqual(b[12:-4],bytes((5,2,0,1,0,0,0,2)))
        self.assertEqual(zlib.crc32(b[:-4]),struct.unpack('<I',b[-4:])[0])
        mock.corrupt=True
        with self.assertRaisesRegex(ProtocolError,'mismatch'): c.info()


    def test_uncertain_single_write_stops_communication(self):
        for mode in ('lost','echo','readback'):
            with self.subTest(mode=mode):
                mock=Mock()
                ops=[]
                def exchange(p):
                    ops.append(p[1])
                    r=bytearray(mock(p))
                    if p[1]==3:
                        if mode=='lost': raise OSError('lost response')
                        if mode=='echo': r[8]^=1
                    if p[1]==2 and mode=='readback': r[8]=4
                    return bytes(r)
                c=Client(exchange)
                with self.assertRaisesRegex(ProtocolError,'uncertain'): c.set(0,0,(6,0,0,0))
                self.assertEqual(mock.writes,1)
                count=len(ops)
                with self.assertRaisesRegex(ProtocolError,'stopped'): c.info()
                self.assertEqual(len(ops),count)

    def test_transport(self):
        class Device:
            response=bytes(17)
            count=17
            def send_feature_report(self,b):
                self.sent=b
                return self.count
            def get_feature_report(self,i,n):
                self.request=(i,n)
                return self.response
        d=Device(); t=HidTransport(d)
        self.assertEqual(t(bytes(16)),bytes(16))
        self.assertEqual(d.sent,bytes(17)); self.assertEqual(d.request,(0,17))
        d.response=bytes(16)
        with self.assertRaises(ProtocolError): t(bytes(16))
        d.count=16
        with self.assertRaises(ProtocolError): t(bytes(16))
        class Hid:
            @staticmethod
            def enumerate(): return [{'usage_page':0xf1d0,'usage':1},{'usage_page':0xff44,'usage':1}]
        self.assertEqual(len(devices(Hid)),1)


if __name__=='__main__': unittest.main()

from pathlib import Path
import subprocess
import sys
import tempfile
import unittest

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / 'tools'))
from backup_packets import validate_envelope, public_key_envelope, symmetric_key_envelope, public_key_candidates, MAX_CIPHERTEXT


class PacketTest(unittest.TestCase):
	def test_boundaries(self):
		# パケット境界検査は暗号検証ではない。本文は試験用のダミー値とする。
		key = b'\x84\x01\x03'
		password = b'\x8c\x01\x04'
		body = b'\x01' + b'x'*80
		for header in (b'\xd2'+bytes([len(body)]), b'\xd2\xff'+len(body).to_bytes(4,'big')):
			validate_envelope(key+header+body, True, False)
			validate_envelope(password+header+body, False, True)
			validate_envelope(key+password+header+body, True, True)
		partial = b'\xd2\xe9\x01'+b'x'*511+b'\xe9'+b'y'*512+b'\x00'
		validate_envelope(key+partial, True, False)
		large = b'\xd2\xc0\x00\x01'+b'x'*191
		validate_envelope(key+large, True, False)
		good = key+b'\xd2'+bytes([len(body)])+body
		for data in (good+good, good+b'\x00', good+key, good[:-1], key, key*9+good[len(key):], key+password+password+good[len(key):], b'\x87'+good[1:], key+b'\xd2\xff\xff\xff\xff\xff', key+b'\xd2\x01\x02', key+partial[:-1], key+b'\xd2\xe8'+b'x'*256+b'\x00', key+b'\xc9\x01\x01', b'x'*(MAX_CIPHERTEXT+1)):
			with self.subTest(size=len(data)):
				with self.assertRaises(ValueError):
					validate_envelope(data, True, False)
		for public,symmetric in ((False,False),(False,True),(True,True)):
			with self.assertRaises(ValueError):
				validate_envelope(good, public, symmetric)

	def test_public_key_selection(self):
		# 順序や部分長に関わらず、選択した暗号パケットのバイト列を変更しない。
		key = b"\x84\x01\x03"
		password = b"\x8c\x01\x04"
		body = b"\xd2\xe9\x01" + b"x"*511 + b"\xe9" + b"y"*512 + b"\x00"
		for data in (key+password+body, password+key+body, key+password+key+body):
			selected = public_key_envelope(data)
			self.assertEqual(selected, key*(2 if data.count(key)==2 else 1)+body)
			validate_envelope(selected, True, False)
		for bad in (key+body, password+body, key+password+body[:-1], key+password+password+body, key+password+body+b"\x00"):
			with self.assertRaises(ValueError):
				public_key_envelope(bad)

	def test_symmetric_key_selection(self):
		# 複数受信者・パケット順序・部分長の有無にかかわらず本文を変更しない。
		key = b"\x84\x01\x03"
		password = b"\x8c\x01\x04"
		for body in (b"\xd2\x02\x01x", b"\xd2\xe9\x01" + b"x"*511 + b"\x00"):
			for data in (key+password+body, password+key+body, key+password+key+body):
				selected = symmetric_key_envelope(data)
				self.assertEqual(selected, password+body)
				validate_envelope(selected, False, True)
			for bad in (key+body, password+body, key+password+body[:-1], key+password+password+body, key+password+body+b"\x00"):
				with self.assertRaises(ValueError):
					symmetric_key_envelope(bad)

	def test_explicit_recipient_candidates(self):
		password=b'\x8c\x01\x04'
		body=b'\xd2\x02\x01x'
		first=b'\x84\x0b\x03'+bytes.fromhex('0102030405060708')+b'\x01x'
		second=b'\xc1\x0b\x03'+bytes.fromhex('AABBCCDDEEFF0011')+b'\x01y'
		self.assertEqual(public_key_candidates(first+password+second+body), [('0102030405060708',first+body),('AABBCCDDEEFF0011',second+body)])
		for bad in (b'\x84\x01\x03',b'\x84\x0b\x03'+bytes(8)+b'\x01x',first[:2]+b'\x06'+first[3:]):
			with self.assertRaises(ValueError):
				public_key_candidates(bad+password+body)

	def test_gpg_messages(self):
		# GnuPGの実出力で3方式・短い確定長・長い部分長を検査する。
		with tempfile.TemporaryDirectory() as directory:
			home = Path(directory)
			def run(options, data=None):
				return subprocess.run(['gpg','--no-options','--homedir',str(home),'--batch','--no-tty','--pinentry-mode','loopback','--passphrase','test-only-passphrase',*options],input=data,capture_output=True,timeout=30,check=True).stdout
			try:
				run(['--quick-generate-key','KeyCore framing test <framing@example.invalid>','rsa2048','encr','1d'])
				fpr = next(line.split(':')[9] for line in run(['--with-colons','--list-keys']).decode().splitlines() if line.startswith('fpr:'))
				for public,symmetric in ((True,False),(False,True),(True,True)):
					options=['--rfc4880','--compress-algo','none','--cipher-algo','AES256','--s2k-cipher-algo','AES256','--trust-model','always']
					if public:
						options+=['--recipient',fpr,'--encrypt']
					if symmetric:
						options+=['--symmetric']
					for size in (40,8192,131072):
						with self.subTest(public=public,symmetric=symmetric,size=size):
							cipher=run(options,b'x'*size)
							validate_envelope(cipher,public,symmetric)
							for bad in (cipher+cipher,cipher+b'\x00',cipher[:-1]):
								with self.assertRaises(ValueError):
									validate_envelope(bad,public,symmetric)
			finally:
				subprocess.run(['gpgconf','--homedir',str(home),'--kill','all'],capture_output=True)


if __name__=='__main__':
	unittest.main()

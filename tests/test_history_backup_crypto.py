import os
from pathlib import Path
import shutil
import subprocess
import tempfile
import unittest
from test_history_backup_document import fixture, compact_fixture

from backup_openpgp import OpenPGP, BackupCryptoError
from backup_passphrase import PassphraseBackup
from backup_mixed import MixedBackup
from selective_backup import export_device_history, export_device_entry


@unittest.skipUnless(os.name == 'posix' and shutil.which('gpg') and shutil.which('gpgconf'), 'requires POSIX and GnuPG')
class HistoryBackupCryptoTest(unittest.TestCase):
	def test_roundtrip(self):
		_, whole, _ = fixture()
		compact, _ = compact_fixture()
		with tempfile.TemporaryDirectory() as directory:
			root = Path(directory)
			key, public, empty = (root / name for name in ('key', 'public', 'empty'))
			for home in (key, public, empty):
				home.mkdir(mode=0o700)
			def gpg(home, args, data=None):
				return subprocess.run(['gpg','--no-options','--homedir',str(home),'--batch','--no-tty']+args, input=data, capture_output=True, timeout=30, check=True).stdout
			try:
				# 試験専用鍵のみを用い、実際の利用者の鍵リングにはアクセスしない。
				gpg(key,['--pinentry-mode','loopback','--passphrase','','--quick-generate-key','KeyCore test <test@example.invalid>','rsa2048','encr','1d'])
				fpr = next(line.split(':')[9] for line in gpg(key,['--with-colons','--list-keys']).decode().splitlines() if line.startswith('fpr:'))
				gpg(public,['--import'],gpg(key,['--export',fpr]))
				password = b'keycore synthetic test passphrase'
				for data in (export_device_history('keyboard',whole,dict(version=1,items=[])), export_device_entry(whole,20), export_device_history('keyboard',compact), export_device_entry(compact,20)):
					with self.subTest(size=len(data)):
						cipher = PassphraseBackup(empty).encrypt(data,password)
						self.assertEqual(PassphraseBackup(empty).decrypt(cipher,password),data)
						cipher = OpenPGP(public).encrypt(data,[fpr])
						self.assertEqual(OpenPGP(key).decrypt(cipher),data)
						cipher = MixedBackup(public).encrypt(data,[fpr],password)
						self.assertEqual(MixedBackup(empty).decrypt(cipher,password),data)
						self.assertEqual(MixedBackup(key).decrypt_with_key(cipher),data)
						for bad in (cipher[:-1],cipher[:-20]+bytes([cipher[-20]^1])+cipher[-19:]):
							with self.assertRaises(BackupCryptoError):
								MixedBackup(empty).decrypt(bad,password)
			finally:
				for home in (key, public, empty):
					subprocess.run(['gpgconf','--homedir',str(home),'--kill','all'],capture_output=True)


if __name__ == '__main__':
	unittest.main()

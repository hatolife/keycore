"""0132。M33試験で照合する使い捨ての2要求と通信記録を作る。"""
import os
import subprocess
import sys
from pathlib import Path

from credential_tls import message, check_creation, check_auth, create, command, registration


def build(executable):
	if not __debug__:
		raise RuntimeError('assertions required')
	enrollment = registration()
	rp = 'arm.keycore.test'
	user, client, token = (os.urandom(n) for n in (64, 32, 32))
	raw = create(rp, user, client, token, [os.urandom(160)], {'rk':False, 'up':True}, True, True)
	with subprocess.Popen([executable], stdin=subprocess.PIPE, stdout=subprocess.PIPE) as target:
		target.stdin.write(enrollment+message(rp, token, raw))
		target.stdin.flush()
		wire = target.stdout.read(450)
		source = check_creation(wire, enrollment, rp, user, client, 0, True)
		client, token = os.urandom(32), os.urandom(32)
		cmd = command(rp, client, source.credential_id, token)
		target.stdin.write(message(rp, token, cmd))
		target.stdin.close()
		signature = target.stdout.read(177)
		check_auth(signature, rp, source, client, 1)
		assert target.wait(timeout=10) == 0 and not target.stdout.read()
		assert Path('public.bin').read_bytes() == wire[:418]+signature
	print('CTAP2 test vectors: packed registration and subsequent assertion verified by Python-FIDO2 PASS')


if __name__ == '__main__':
	build(*sys.argv[1:])

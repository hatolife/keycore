"""試験専用。個体登録と、同じ資格情報を使う2種類の認証要求を生成する。"""
import os
import sys

from assertion_vectors import sha, command
from se050_enrollment import registration


def requests():
	rp = 'sign.keycore.test'
	credential, client, token = (os.urandom(32) for i in range(3))
	plain, proof = (command(rp, client, credential, t, {'up': True}) for t in (None, token))
	assert len(plain) == 118 and len(proof) == 155
	return sha(rp.encode())+sha(credential)+client+token+sha(plain)+sha(proof)+plain+proof


if __name__ == '__main__':
	if sys.stdout.isatty():
		raise SystemExit('pipe the test registration and requests to the isolated evaluation')
	sys.stdout.buffer.write(registration()+requests())

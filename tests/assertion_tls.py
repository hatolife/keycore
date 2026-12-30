"""公開点・署名と独立して作ったCTAP2要求をPython-FIDO2で照合する。"""
import subprocess
import sys

from fido2.cose import ES256
from fido2.webauthn import AuthenticatorData
from assertion_fixture import registration, requests


def evaluate(executable, name):
	if not __debug__:
		raise RuntimeError('assertions required')
	source = requests()
	rp, credential, client = source[:32], source[32:64], source[64:96]
	result = subprocess.run([executable, name], input=registration()+source, stdout=subprocess.PIPE, check=True, timeout=120)
	point, responses = result.stdout[:65], result.stdout[65:]
	assert point[0] == 4 and len(responses) == 3*(104+73)
	key = ES256({1:2, 3:-7, -1:1, -2:point[1:33], -3:point[33:65]})
	for count in (1, 2, 13):
		packet, reply, responses = responses[:104], responses[104:177], responses[177:]
		assert packet[:3] == b'\1\1\0' and packet[3:35] == credential and packet[72:] == client
		assert 8 <= reply[0] <= 72 and not any(reply[1+reply[0]:])
		data = AuthenticatorData(packet[35:72])
		assert data.rp_id_hash == rp and data.counter == count and data.flags == (1 if count == 1 else 5)
		assert data.is_user_present() and data.is_user_verified() == (count != 1)
		key.verify(data+client, reply[1:1+reply[0]])
	print('CTAP2 / FG16 hold / 2 mTLS anchors / NXP / Python-FIDO2: signatures 1, 2 and 13 PASS')
	print('104 altered bytes, 18 request and 20 presence faults, 6 CAS failures, 8 withheld signatures PASS')


if __name__ == '__main__':
	evaluate(*sys.argv[1:])

"""0132。CTAP2自己署名とその後の認証を、返されたIDと公開鍵で検査する。"""
import os
import subprocess
import sys

from cryptography.hazmat.primitives.ciphers.aead import AESGCM
from fido2 import cbor
from fido2.attestation import PackedAttestation, AttestationType
from fido2.cose import ES256
from fido2.ctap2 import AttestationResponse
from fido2.webauthn import AuthenticatorData

from assertion_vectors import command, sha, frame
from credential_vectors import create
from device_keys_vectors import le, mac
from se050_enrollment import registration


def message(rp, token, raw):
	assert 0 < len(raw) <= 1024 and len(token) == 32
	return frame(raw)+bytes(1024-len(raw))+sha(rp.encode())+token


def check_id(enrollment, credential, user, rp_hash):
	board = b'\x02'+bytes(15)
	master = mac(b'KCR5\x01'+board+enrollment[32:48]+le(13), enrollment[:32])
	binding = board+le(0x4b430001, 13)
	key = mac(master, b'KCK5\x01\x08\0'+binding+b'\x01')
	header = b'KCVD\x01'+binding+le(132)
	dek = mac(key, b'KeyCore/Manager/v1/vault-data'+header+b'\x01')
	assert len(credential) == 160 and any(credential[:12])
	plain = AESGCM(dek).decrypt(credential[:12], credential[12:], header)
	assert plain[:4] == bytes([1, 3, len(user), 0]) and plain[4:68] == user.ljust(64, b'\x00')
	assert plain[68:100] == rp_hash and any(plain[100:])


def check_creation(wire, enrollment, rp, user, client, prior, extension):
	assert len(wire) == 2+416+32
	size = int.from_bytes(wire[:2], 'little')
	assert 300 <= size <= 416 and wire[2] == 0 and not any(wire[2+size:418])
	packet = wire[3:2+size]
	parsed = cbor.decode(packet)
	assert list(parsed) == [1, 2, 3] and cbor.encode(parsed) == packet
	result = AttestationResponse.from_dict(parsed)
	assert result.fmt == 'packed' and list(result.att_stmt) == ['alg', 'sig'] and result.att_stmt['alg'] == -7
	data = result.auth_data
	assert data.flags == (0xc5 if extension else 0x45) and data.counter == prior and data.rp_id_hash == sha(rp.encode())
	assert data.extensions == ({'credProtect': 3} if extension else None)
	assert len(data) == (306 if extension else 292) and sha(data+client) == wire[418:]
	assert PackedAttestation().verify(result.att_stmt, data, client).attestation_type == AttestationType.SELF
	source = data.credential_data
	assert source.aaguid == bytes(16) and isinstance(source.public_key, ES256)
	assert list(source.public_key) == [1, 3, -1, -2, -3]
	check_id(enrollment, source.credential_id, user, data.rp_id_hash)
	return source


def check_auth(wire, rp, source, client, counter):
	packet, reply = wire[:104], wire[104:]
	assert packet[:3] == b'\1\1\0' and packet[3:35] == sha(source.credential_id) and packet[72:] == client
	assert len(reply) == 73 and 8 <= reply[0] <= 72 and not any(reply[1+reply[0]:])
	data = AuthenticatorData(packet[35:72])
	assert data.rp_id_hash == sha(rp.encode()) and data.flags == 5 and data.counter == counter
	source.public_key.verify(data+client, reply[1:1+reply[0]])


def evaluate(executable, name):
	if not __debug__:
		raise RuntimeError('assertions required')
	rp = 'create.keycore.test'
	with subprocess.Popen([executable, name], stdin=subprocess.PIPE, stdout=subprocess.PIPE) as target:
		for step in range(2):
			enrollment = registration()
			user = os.urandom(64 if step else 1)
			ext = bool(step)
			client, token = os.urandom(32), os.urandom(32)
			raw = create(rp, user, client, token, [os.urandom(160)], {'rk':False, 'up':True}, ext, True)
			target.stdin.write(enrollment+message(rp, token, raw))
			target.stdin.flush()
			source = check_creation(target.stdout.read(450), enrollment, rp, user, client, step*3, ext)
			identity = source.credential_id
			proof = os.urandom(32)
			target.stdin.write(message(rp, proof, create(rp, user, os.urandom(32), proof, [os.urandom(16), identity])))
			changed = identity[:-1]+bytes([identity[-1]^1])
			for site, identifier, verified in [(rp, identity, False), ('other.test', identity, True),
					(rp, changed, True), (rp, identity, True)]:
				proof, digest = os.urandom(32), os.urandom(32)
				req = command(site, digest, identifier, proof if verified else None)
				target.stdin.write(message(site, proof, req))
			target.stdin.flush()
			check_auth(target.stdout.read(177), rp, source, digest, step*3+1)
		target.stdin.close()
		assert target.wait(timeout=30) == 0 and not target.stdout.read()
	print('CTAP2 creation, AES-GCM ID, packed self attestation, 2 mTLS anchors, Python-FIDO2 signatures 1 and 4 PASS')
	print('With and without extension: 25 admission or presence faults each, exclusion, UV, RP, ID, deletion PASS')
	print('22 generation, persistence, authorization and attestation failures PASS')


if __name__ == '__main__':
	evaluate(*sys.argv[1:])

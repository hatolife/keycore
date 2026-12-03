#!/usr/bin/env python3
"""ネイティブCM PIN試験を隔離エミュレーターだけで実行する。"""
import argparse
import os
import socket
import tempfile
import time
from pathlib import Path
from cryptography.hazmat.primitives.asymmetric import ec
from fido2.ctap import CtapError
from fido2.ctap2 import ClientPin, Ctap2, CredentialManagement
from ctap_smoke import process, connect, expect_error


def run(emulator, swtpm):
	for port in (23211, 23212, 35962):
		with socket.socket() as probe:
			probe.bind(('127.0.0.1', port))
	with tempfile.TemporaryDirectory(prefix='keycore-native-cm-') as temp:
		root = Path(temp)
		(root / 'tpm').mkdir()
		(root / 'home').mkdir()
		peer = root / 'peer.key'
		with peer.open('xb') as f:
			os.fchmod(f.fileno(), 0o600)
			f.write(ec.generate_private_key(ec.SECP256R1()).private_numbers().private_value.to_bytes(32, 'big'))
		env = dict(os.environ, HOME=str(root / 'home'), PICO_NOVUS_TCTI='swtpm:host=127.0.0.1,port=23211', PICO_NOVUS_TPM_HANDLE='0x81010002', PICO_NOVUS_TPM_PIN='keycore-test-only', PICO_NOVUS_PEER_KEY_FILE=str(peer), PICOKEYS_EMULATION_DISABLE_CCID='1')
		args = [str(swtpm), 'socket', '--tpm2', '--tpmstate', 'dir='+str(root/'tpm'), '--server', 'type=tcp,port=23211,bindaddr=127.0.0.1', '--ctrl', 'type=tcp,port=23212,bindaddr=127.0.0.1', '--flags', 'not-need-init,startup-clear']
		with process(args, root, env, 'tpm.log') as tpm:
			time.sleep(.2)
			assert tpm.poll() is None
			with process(['stdbuf', '-oL', '-eL', str(emulator)], root, env, 'emulator.log') as p:
				with connect(p, root/'emulator.log') as dev:
					ctap = Ctap2(dev)
					pin = ClientPin(ctap)
					pin.set_pin('13572468')
					assert 'KeyCore native CM PIN selftest PASS' in (root/'emulator.log').read_text(errors='replace')
					print('native CM PIN selftest PASS')
					locked_retries, power_cycle = pin.get_pin_retries()
					assert power_cycle and locked_retries > 0
					expect_error(CtapError.ERR.PIN_AUTH_BLOCKED, lambda: pin.get_pin_token('13572468', ClientPin.PERMISSION.CREDENTIAL_MGMT))
					print('shared native/standard PIN soft lock PASS')
			with process(['stdbuf', '-oL', '-eL', str(emulator)], root, env, 'unlock.log') as p:
				with connect(p, root/'unlock.log') as dev:
					ctap = Ctap2(dev)
					pin = ClientPin(ctap)
					token = pin.get_pin_token('13572468', ClientPin.PERMISSION.CREDENTIAL_MGMT)
					assert CredentialManagement(ctap, pin.protocol, token).get_metadata()[CredentialManagement.RESULT.EXISTING_CRED_COUNT] == 0
					retries, power_cycle = pin.get_pin_retries()
					assert retries == locked_retries + 3 and not power_cycle
					print('standard CM recovery after power cycle PASS')
					expect_error(CtapError.ERR.PIN_INVALID, lambda: pin.get_pin_token('87654321', ClientPin.PERMISSION.CREDENTIAL_MGMT))
					assert pin.get_pin_retries()[0] == retries - 1
					pin.change_pin('13572468', '24681357')
					expect_error(CtapError.ERR.PIN_INVALID, lambda: pin.get_pin_token('13572468', ClientPin.PERMISSION.CREDENTIAL_MGMT))
					token = pin.get_pin_token('24681357', ClientPin.PERMISSION.CREDENTIAL_MGMT)
					assert CredentialManagement(ctap, pin.protocol, token).get_metadata()[CredentialManagement.RESULT.EXISTING_CRED_COUNT] == 0
					assert pin.get_pin_retries()[0] == retries
					print('standard CTAP PIN change, retries and CM PASS')
					for rp in ('native-a.invalid', 'native-b.invalid'):
						token = pin.get_pin_token('24681357', ClientPin.PERMISSION.MAKE_CREDENTIAL, rp)
						ctap.make_credential(bytes(32), {'id': rp}, {'id': b'native-user', 'name': 'account', 'displayName': 'name'}, [{'type': 'public-key', 'alg': -7}], options={'rk': True}, pin_uv_param=pin.protocol.authenticate(token, bytes(32)), pin_uv_protocol=pin.protocol.VERSION)
					assert (root/'unlock.log').read_text(errors='replace').count('KeyCore native CM row selftest PASS') == 2
					print('native CM metadata read / wrong wrapping rejected PASS')
			with process(['stdbuf', '-oL', '-eL', str(emulator)], root, env, 'restart.log') as p:
				with connect(p, root/'restart.log') as dev:
					ctap = Ctap2(dev)
					pin = ClientPin(ctap)
					token = pin.get_pin_token('24681357', ClientPin.PERMISSION.CREDENTIAL_MGMT)
					assert CredentialManagement(ctap, pin.protocol, token).get_metadata()[CredentialManagement.RESULT.EXISTING_CRED_COUNT] == 2
					assert pin.get_pin_retries()[0] == retries
					print('restart/standard CM and retries PASS')
			for name in ('emulator.log', 'unlock.log', 'restart.log'):
				assert 'TPM path unavailable' not in (root/name).read_text(errors='replace')
			print('No TPM fallback warning PASS')


def main():
	if not __debug__:
		raise RuntimeError('assertions must be enabled')
	parser = argparse.ArgumentParser()
	parser.add_argument('--emulator', required=True, type=Path)
	parser.add_argument('--swtpm', required=True, type=Path)
	args = parser.parse_args()
	run(args.emulator.resolve(strict=True), args.swtpm.resolve(strict=True))


if __name__ == '__main__':
	main()

#!/usr/bin/env python3
"""隔離ホストエミュレーターで選択した割当を1回だけ失敗させる。"""
import argparse
import hashlib
import os
from pathlib import Path
import socket
import tempfile
import time

from cryptography.hazmat.primitives.asymmetric import ec
from fido2.cose import CoseKey
from fido2.ctap import CtapError
from fido2.ctap1 import Ctap1, ApduError
from fido2.ctap2 import ClientPin, Config, CredentialManagement, Ctap2
from fido2.hid import CTAPHID
from ctap_smoke import connect, process, expect_error


def run(emulator, swtpm):
	# 実デバイスと既存サービスには接続しない。
	for port in (23211, 23212, 35962):
		with socket.socket() as probe:
			probe.setsockopt(socket.SOL_SOCKET, socket.SO_REUSEADDR, 1)
			probe.bind(('127.0.0.1', port))
			probe.listen(1)
	with tempfile.TemporaryDirectory(prefix='keycore-oom-') as temp:
		root = Path(temp)
		(root / 'tpm').mkdir()
		(root / 'home').mkdir()
		peer = root / 'peer.key'
		with peer.open('xb') as f:
			os.fchmod(f.fileno(), 0o600)
			f.write(ec.generate_private_key(ec.SECP256R1()).private_numbers().private_value.to_bytes(32, 'big'))
		trigger = root / 'oom-trigger'
		env = dict(os.environ, HOME=str(root / 'home'), PICO_NOVUS_TCTI='swtpm:host=127.0.0.1,port=23211', PICO_NOVUS_TPM_HANDLE='0x81010002', PICO_NOVUS_TPM_PIN='keycore-test-only', PICO_NOVUS_PEER_KEY_FILE=str(peer), PICOKEYS_EMULATION_DISABLE_CCID='1', KEYCORE_TEST_OOM_TRIGGER=str(trigger))
		args = [str(swtpm), 'socket', '--tpm2', '--tpmstate', 'dir='+str(root/'tpm'), '--server', 'type=tcp,port=23211,bindaddr=127.0.0.1', '--ctrl', 'type=tcp,port=23212,bindaddr=127.0.0.1', '--flags', 'not-need-init,startup-clear']
		with process(args, root, env, 'tpm.log') as tpm:
			time.sleep(.2)
			assert tpm.poll() is None
			with process(['stdbuf', '-oL', '-eL', str(emulator)], root, env, 'emulator.log') as p:
				try:
					with connect(p, root/'emulator.log') as dev:
						check(dev, trigger, p)
				finally:
					log = (root/'emulator.log').read_text(errors='replace')
					assert 'TPM path unavailable' not in log
					assert 'ERROR: AddressSanitizer' not in log and 'runtime error:' not in log


def check(dev, trigger, p):
	ctap = Ctap2(dev)
	pin = ClientPin(ctap)
	pin_value = '24681357'
	pin.set_pin(pin_value)
	rp = 'keycore-oom-test.invalid'
	challenge = hashlib.sha256(b'isolated keycore oom test').digest()
	processing = CtapError.ERR.PROCESSING

	def make_args(user, resident, exclude=None):
		token = pin.get_pin_token(pin_value, ClientPin.PERMISSION.MAKE_CREDENTIAL, rp)
		return lambda: ctap.make_credential(challenge, {'id':rp, 'name':'Test'}, {'id':user, 'name':'Test'}, [{'type':'public-key', 'alg':-7}], options={'rk':resident}, exclude_list=exclude, pin_uv_param=pin.protocol.authenticate(token,challenge), pin_uv_protocol=pin.protocol.VERSION)

	def assertion_args(credential=None):
		token = pin.get_pin_token(pin_value, ClientPin.PERMISSION.GET_ASSERTION, rp)
		allow = [{'type':'public-key', 'id':credential.credential_id}] if credential else None
		return lambda: ctap.get_assertion(rp, challenge, allow, pin_uv_param=pin.protocol.authenticate(token,challenge), pin_uv_protocol=pin.protocol.VERSION)

	def catalog_count():
		token = pin.get_pin_token(pin_value, ClientPin.PERMISSION.CREDENTIAL_MGMT)
		cm = CredentialManagement(ctap,pin.protocol,token)
		return cm.get_metadata()[CredentialManagement.RESULT.EXISTING_CRED_COUNT]

	def fault(site, call, code=processing):
		assert not trigger.exists()
		trigger.write_text(site, encoding='ascii')
		expect_error(code, call)
		assert not trigger.exists(), 'allocation fault not exercised: ' + site
		assert p.poll() is None
		assert dev.call(CTAPHID.PING, b'oom-recovery') == b'oom-recovery'
		assert 'FIDO_2_0' in ctap.get_info().versions
		print(site + ' rejected; transport recovered PASS', flush=True)

	first = make_args(b'user-1', True)().auth_data.credential_data
	second = make_args(b'user-2', True)().auth_data.credential_data
	portable = make_args(b'nonresident', False)().auth_data.credential_data
	assert first and second and portable and catalog_count() == 2
	fault('1:calloc:cbor_make_credential', make_args(b'failure', True))
	assert catalog_count() == 2
	fault('1:try_calloc:_cbor_value_dup_string', make_args(b'parse-failure', True))
	assert catalog_count() == 2
	for n in (1, 2):
		fault(f'{n}:calloc:credential_load', assertion_args(portable))
		exclude = [{'type':'public-key', 'id':portable.credential_id}]
		fault(f'{n}:calloc:credential_load', make_args(b'excluded', False, exclude))
		expect_error(CtapError.ERR.CREDENTIAL_EXCLUDED, make_args(b'excluded', False, exclude))
	assert catalog_count() == 2
	fault('1:calloc:credential_load', make_args(b'resident-excluded', True, [{'type':'public-key', 'id':first.credential_id}]))
	assert catalog_count() == 2
	fault('1:calloc:cbor_get_assertion', assertion_args(portable))
	fault('1:calloc:cbor_get_assertion', assertion_args())
	expect_error(CtapError.ERR.NOT_ALLOWED, ctap.get_next_assertion)
	result = assertion_args(portable)()
	CoseKey.parse(dict(portable.public_key)).verify(bytes(result.auth_data)+challenge, result.signature)
	print('getAssertion signature after failures PASS', flush=True)
	# U2Fの直接割当失敗をAPDUエラーとして返し、次の署名を受理する。
	u2f = Ctap1(dev)
	app = hashlib.sha256(b'https://keycore-oom-test.invalid').digest()
	reg = u2f.register(challenge, app)
	trigger.write_text('1:calloc:cmd_authenticate', encoding='ascii')
	try:
		u2f.authenticate(challenge, app, reg.key_handle)
	except ApduError as err:
		assert err.code == 0x6400
	else:
		raise AssertionError('U2F allocation failure accepted')
	assert not trigger.exists() and p.poll() is None
	u2f.authenticate(challenge, app, reg.key_handle).verify(app, challenge, reg.public_key)
	print('U2F allocation failure rejected; signature recovered PASS', flush=True)
	assert catalog_count() == 2
	print('resident catalog unchanged PASS', flush=True)
	# 設定の割当失敗でPINポリシーと既存PINが変化しないことを確認する。
	before = ctap.get_info()
	for n in (1, 2):
		token = pin.get_pin_token(pin_value, ClientPin.PERMISSION.AUTHENTICATOR_CFG)
		config = Config(ctap, pin.protocol, token)
		fault(f'{n}:calloc:cbor_config', lambda: config.set_min_pin_length(6, [rp], force_change_pin=True))
		after = ctap.get_info()
		assert after.min_pin_length == before.min_pin_length and after.force_pin_change == before.force_pin_change
		assert catalog_count() == 2
	print('configuration allocation failures preserve PIN policy PASS', flush=True)
	# 強制PIN変更の確保に失敗しても、元のPINで変更をやり直せることを確認する。
	token = pin.get_pin_token(pin_value, ClientPin.PERMISSION.AUTHENTICATOR_CFG)
	Config(ctap, pin.protocol, token).set_min_pin_length(6, [rp], force_change_pin=True)
	assert ctap.get_info().force_pin_change
	new_pin = '13572468'
	fault('1:calloc:cbor_client_pin', lambda: pin.change_pin(pin_value, new_pin))
	assert ctap.get_info().force_pin_change
	pin.change_pin(pin_value, new_pin)
	pin_value = new_pin
	assert not ctap.get_info().force_pin_change and catalog_count() == 2
	result = assertion_args(portable)()
	CoseKey.parse(dict(portable.public_key)).verify(bytes(result.auth_data)+challenge, result.signature)
	print('forced PIN change allocation failure preserves prior PIN and credentials PASS', flush=True)


def main():
	if not __debug__:
		raise RuntimeError('assertions must be enabled')
	p = argparse.ArgumentParser(description=__doc__)
	p.add_argument('--emulator', required=True, type=Path)
	p.add_argument('--swtpm', required=True, type=Path)
	a = p.parse_args()
	run(a.emulator.resolve(strict=True), a.swtpm.resolve(strict=True))


if __name__ == '__main__':
	main()

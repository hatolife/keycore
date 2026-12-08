#!/usr/bin/env python3
"""Run only against an isolated, loopback-only Pico Fido emulator."""
import argparse
import hashlib
import os
from pathlib import Path
import socket
import sys
import subprocess
import tempfile
import time
from contextlib import contextmanager, nullcontext

from cryptography.hazmat.primitives.asymmetric import ec
from fido2.cose import CoseKey
from fido2.ctap import CtapError
from fido2.ctap1 import Ctap1, ApduError
from fido2.ctap2 import ClientPin, CredentialManagement, Ctap2
from fido2.hid import CTAPHID, CtapHidDevice
from fido2.hid.base import CtapHidConnection, HidDescriptor

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / 'tools'))
from credential_management_service import CredentialManagementService
from manager_access import Action, ManagerAccess


class Connection(CtapHidConnection):
	def __init__(self):
		self.socket = socket.create_connection(('127.0.0.1', 35962), timeout=5)

	def exact(self, size):
		data = bytearray()
		while len(data) < size:
			part = self.socket.recv(size - len(data))
			if not part:
				raise EOFError('emulator disconnected')
			data.extend(part)
		return bytes(data)

	def read_packet(self):
		size = int.from_bytes(self.exact(2), 'big')
		if size != 64:
			raise RuntimeError('unexpected HID packet length')
		return self.exact(size)

	def write_packet(self, data):
		self.socket.sendall(len(data).to_bytes(2, 'big') + data)

	def close(self):
		self.socket.close()


@contextmanager
def process(args, root, env, name):
	with (root / name).open('wb') as log:
		p = subprocess.Popen(args, cwd=root, env=env, stdout=log, stderr=subprocess.STDOUT, stdin=subprocess.DEVNULL)
		try:
			yield p
		finally:
			if p.poll() is None:
				p.terminate()
				try:
					p.wait(timeout=3)
				except subprocess.TimeoutExpired:
					p.kill()
					p.wait()


def connect(p, log):
	for _ in range(100):
		if p.poll() is not None:
			raise RuntimeError('emulator stopped')
		text = log.read_text(errors='replace')
		if 'TPM path unavailable' in text:
			raise RuntimeError('TPM fallback is not allowed')
		if 'SCAN' in text and 'HID server listening on 127.0.0.1:' in text:
			return CtapHidDevice(HidDescriptor('keycore-test', 0, 0, 64, 64, 'test', None), Connection())
		time.sleep(.05)
	raise RuntimeError('loopback-only emulator not ready')


def expect_error(code, call):
	try:
		call()
	except CtapError as err:
		if err.code != code:
			raise AssertionError(f'expected {code}, received {err.code}') from err
	else:
		raise AssertionError(f'expected {code}, request succeeded')


def check_transport(dev):
	# 複数HIDフレームで往復するデータの完全性を確認する。
	data = bytes(range(256)) * 3
	assert dev.call(CTAPHID.PING, data) == data
	print('CTAPHID fragmented PING PASS')


def check_make(ctap, pin, pin_value, rp, challenge, cred):
	# 誤った認証パラメーターと既存認証情報の重複登録を拒否する。
	token = pin.get_pin_token(pin_value, ClientPin.PERMISSION.MAKE_CREDENTIAL, rp)
	param = pin.protocol.authenticate(token, challenge)
	bad = bytes([param[0] ^ 1]) + param[1:]
	args = (challenge, {'id':rp,'name':'KeyCore test'}, {'id':b'local-test-user','name':'Test'}, [{'type':'public-key','alg':-7}])
	expect_error(CtapError.ERR.PIN_AUTH_INVALID, lambda: ctap.make_credential(*args, options={'rk':True}, pin_uv_param=bad, pin_uv_protocol=pin.protocol.VERSION))
	print('makeCredential bad PIN auth rejected PASS')
	expect_error(CtapError.ERR.CREDENTIAL_EXCLUDED, lambda: ctap.make_credential(*args, exclude_list=[{'type':'public-key','id':cred.credential_id}], options={'rk':True}, pin_uv_param=param, pin_uv_protocol=pin.protocol.VERSION))
	print('makeCredential duplicate rejected PASS')


def check_assertion(ctap, pin, pin_value, rp, challenge, cred):
	# 認証パラメーターの破損と別RPからの認証情報利用を拒否する。
	descriptors = [{'type':'public-key','id':cred.credential_id}]
	token = pin.get_pin_token(pin_value, ClientPin.PERMISSION.GET_ASSERTION, rp)
	param = pin.protocol.authenticate(token, challenge)
	bad = bytes([param[0] ^ 1]) + param[1:]
	expect_error(CtapError.ERR.PIN_AUTH_INVALID, lambda: ctap.get_assertion(rp, challenge, descriptors, pin_uv_param=bad, pin_uv_protocol=pin.protocol.VERSION))
	print('getAssertion bad PIN auth rejected PASS')
	other = 'other-keycore-test.invalid'
	token = pin.get_pin_token(pin_value, ClientPin.PERMISSION.GET_ASSERTION, other)
	expect_error(CtapError.ERR.NO_CREDENTIALS, lambda: ctap.get_assertion(other, challenge, descriptors, pin_uv_param=pin.protocol.authenticate(token,challenge), pin_uv_protocol=pin.protocol.VERSION))
	print('getAssertion wrong RP rejected PASS')


def run(emulator, swtpm, cm_library=None):
	# ポートが使用中なら既存のサービスに接続せず中止する。
	for port in (23211, 23212, 35962):
		with socket.socket() as probe:
			probe.setsockopt(socket.SOL_SOCKET, socket.SO_REUSEADDR, 1)
			probe.bind(('127.0.0.1', port))
			probe.listen(1)
	with tempfile.TemporaryDirectory(prefix='keycore-ctap-') as temp:
		root = Path(temp)
		(root / 'tpm').mkdir()
		(root / 'home').mkdir()
		peer = root / 'peer.key'
		private = ec.generate_private_key(ec.SECP256R1()).private_numbers().private_value
		with peer.open('xb') as f:
			os.fchmod(f.fileno(), 0o600)
			f.write(private.to_bytes(32, 'big'))
		env = dict(os.environ, HOME=str(root / 'home'), PICO_NOVUS_TCTI='swtpm:host=127.0.0.1,port=23211', PICO_NOVUS_TPM_HANDLE='0x81010002', PICO_NOVUS_TPM_PIN='keycore-test-only', PICO_NOVUS_PEER_KEY_FILE=str(peer), PICOKEYS_EMULATION_DISABLE_CCID='1')
		args = [str(swtpm), 'socket', '--tpm2', '--tpmstate', 'dir='+str(root/'tpm'), '--server', 'type=tcp,port=23211,bindaddr=127.0.0.1', '--ctrl', 'type=tcp,port=23212,bindaddr=127.0.0.1', '--flags', 'not-need-init,startup-clear']
		# 全ての認証情報は試験専用の一時ディレクトリに限定する。
		rp = 'keycore-test.invalid'
		pin_value = '13572468'
		other_rp = 'retained-keycore-test.invalid'
		challenge = hashlib.sha256(b'keycore test challenge').digest()
		with process(args, root, env, 'tpm.log') as tpm:
			time.sleep(.2)
			if tpm.poll() is not None:
				raise RuntimeError('software TPM failed to start')
			with process(['stdbuf', '-oL', '-eL', str(emulator)], root, env, 'emulator.log') as p:
				with connect(p, root/'emulator.log') as dev:
					ctap = Ctap2(dev)
					assert 'FIDO_2_0' in ctap.info.versions
					print('getInfo PASS')
					check_transport(dev)
					pin = ClientPin(ctap)
					pin.set_pin(pin_value)
					print('setPIN PASS')
					try:
						pin.get_pin_token('87654321', ClientPin.PERMISSION.GET_ASSERTION, rp)
					except CtapError as err:
						assert err.code == CtapError.ERR.PIN_INVALID
					else:
						raise AssertionError('wrong PIN accepted')
					print('wrong PIN rejected PASS')
					pin.change_pin(pin_value, '24681357')
					try:
						pin.get_pin_token(pin_value, ClientPin.PERMISSION.GET_ASSERTION, rp)
					except CtapError as err:
						assert err.code == CtapError.ERR.PIN_INVALID
					else:
						raise AssertionError('old PIN accepted')
					pin_value = '24681357'
					print('changePIN / old PIN rejected PASS')
					token = pin.get_pin_token(pin_value, ClientPin.PERMISSION.MAKE_CREDENTIAL, rp)
					result = ctap.make_credential(challenge, {'id':rp,'name':'KeyCore test'}, {'id':b'local-test-user','name':'Test'}, [{'type':'public-key','alg':-7}], options={'rk':True}, pin_uv_param=pin.protocol.authenticate(token,challenge), pin_uv_protocol=pin.protocol.VERSION)
					cred = result.auth_data.credential_data
					assert cred is not None
					print('makeCredential PASS')
					check_make(ctap, pin, pin_value, rp, challenge, cred)
					# 別RPの認証情報を作り、個別削除で保持されることを検証する。
					token = pin.get_pin_token(pin_value, ClientPin.PERMISSION.MAKE_CREDENTIAL, other_rp)
					retained = ctap.make_credential(challenge, {'id':other_rp,'name':'Retained test'}, {'id':b'retained-user','name':'Retained'}, [{'type':'public-key','alg':-7}], options={'rk':True}, pin_uv_param=pin.protocol.authenticate(token,challenge), pin_uv_protocol=pin.protocol.VERSION).auth_data.credential_data
					assert retained is not None
					u2f = Ctap1(dev)
					assert u2f.get_version() == 'U2F_V2'
					app = hashlib.sha256(b'https://keycore-test.invalid').digest()
					reg = u2f.register(challenge,app)
					reg.verify(app,challenge)
					print('U2F registration / attestation PASS')
			with process(['stdbuf', '-oL', '-eL', str(emulator)], root, env, 'restart.log') as p:
				with connect(p, root/'restart.log') as dev:
					ctap = Ctap2(dev)
					pin = ClientPin(ctap)
					challenge = hashlib.sha256(b'keycore post restart challenge').digest()
					check_assertion(ctap, pin, pin_value, rp, challenge, cred)
					token = pin.get_pin_token(pin_value, ClientPin.PERMISSION.GET_ASSERTION, rp)
					result = ctap.get_assertion(rp, challenge, [{'type':'public-key','id':cred.credential_id}], pin_uv_param=pin.protocol.authenticate(token,challenge), pin_uv_protocol=pin.protocol.VERSION)
					CoseKey.parse(dict(cred.public_key)).verify(bytes(result.auth_data)+challenge,result.signature)
					print('restart/getAssertion signature PASS')
					u2f = Ctap1(dev)
					sig = u2f.authenticate(challenge,app,reg.key_handle)
					sig.verify(app,challenge,reg.public_key)
					assert sig.user_presence & 1
					print('restart/U2F signature PASS')
					try:
						u2f.authenticate(challenge,hashlib.sha256(b'wrong app').digest(),reg.key_handle)
					except ApduError as err:
						assert err.code == 0x6a80
					else:
						raise AssertionError('U2F accepted wrong application')
					print('U2F wrong application rejected PASS')
					# 誤PINおよびCM権限のないトークンでは列挙・削除できない。
					expect_error(CtapError.ERR.PIN_INVALID, lambda: pin.get_pin_token('87654321', ClientPin.PERMISSION.CREDENTIAL_MGMT))
					print('credential management wrong PIN rejected PASS')
					token = pin.get_pin_token(pin_value, ClientPin.PERMISSION.GET_ASSERTION, rp)
					unauthorized = CredentialManagement(ctap,pin.protocol,token)
					expect_error(CtapError.ERR.PIN_AUTH_INVALID, unauthorized.get_metadata)
					expect_error(CtapError.ERR.PIN_AUTH_INVALID, lambda: unauthorized.delete_cred({'type':'public-key','id':cred.credential_id}))
					print('credential management wrong permission rejected PASS')
					token = pin.get_pin_token(pin_value, ClientPin.PERMISSION.CREDENTIAL_MGMT)
					manage = CredentialManagement(ctap,pin.protocol,token)
					R = CredentialManagement.RESULT
					assert manage.get_metadata()[R.EXISTING_CRED_COUNT] == 2
					rps = {entry[R.RP]['id']: entry for entry in manage.enumerate_rps()}
					assert set(rps) == {rp, other_rp}
					for rp_id, expected in ((rp, cred), (other_rp, retained)):
						creds = manage.enumerate_creds(rps[rp_id][R.RP_ID_HASH])
						assert len(creds) == 1 and creds[0][R.CREDENTIAL_ID]['id'] == expected.credential_id
					print('credential enumeration PASS')
					# 試験専用の単一接続・模擬所有者認証・模擬物理承認で管理境界を通す。
					access = ManagerAccess(lambda *_: True)
					access.connection_changed(True)
					access.unlock()
					def open_cm():
						client = ClientPin(ctap)
						return CredentialManagement(ctap, client.protocol, client.get_pin_token(pin_value, ClientPin.PERMISSION.CREDENTIAL_MGMT))
					approved = []
					def physical(intent):
						return bool(approved) and approved.pop() is intent
					service = CredentialManagementService(access, nullcontext, open_cm, physical)
					view = service.refresh()
					assert view['existing'] == 2 and {row['rp_id'] for row in view['rows']} == {rp, other_rp}
					selected = next(row for row in view['rows'] if row['rp_id'] == rp)
					intent = service.prepare_delete(selected['handle'], True)
					access.reauthenticate(Action.DELETE_PASSKEY, intent.target)
					approved.append(intent)
					result = service.delete(intent)
					assert result['existing'] == 1 and len(result['rows']) == 1 and result['rows'][0]['rp_id'] == other_rp
					print('credential deletion PASS')
			with process(['stdbuf', '-oL', '-eL', str(emulator)], root, env, 'deleted.log') as p:
				with connect(p, root/'deleted.log') as dev:
					ctap = Ctap2(dev)
					pin = ClientPin(ctap)
					token = pin.get_pin_token(pin_value, ClientPin.PERMISSION.GET_ASSERTION, rp)
					try:
						ctap.get_assertion(rp, challenge, [{'type':'public-key','id':cred.credential_id}], pin_uv_param=pin.protocol.authenticate(token,challenge), pin_uv_protocol=pin.protocol.VERSION)
					except CtapError as err:
						assert err.code == CtapError.ERR.NO_CREDENTIALS
					else:
						raise AssertionError('deleted credential accepted')
					print('restart/deleted credential rejected PASS')
					token = pin.get_pin_token(pin_value, ClientPin.PERMISSION.GET_ASSERTION, other_rp)
					result = ctap.get_assertion(other_rp, challenge, [{'type':'public-key','id':retained.credential_id}], pin_uv_param=pin.protocol.authenticate(token,challenge), pin_uv_protocol=pin.protocol.VERSION)
					CoseKey.parse(dict(retained.public_key)).verify(bytes(result.auth_data)+challenge,result.signature)
					print('restart/retained credential signature PASS')
					token = pin.get_pin_token(pin_value, ClientPin.PERMISSION.CREDENTIAL_MGMT)
					manage = CredentialManagement(ctap,pin.protocol,token)
					assert manage.get_metadata()[R.EXISTING_CRED_COUNT] == 1
					rps = manage.enumerate_rps()
					assert len(rps) == 1 and rps[0][R.RP]['id'] == other_rp
					print('restart/retained catalog PASS')
					if cm_library is not None:
						from ctap_cm_bridge import run_bridge
						bridge_rp = 'manager-cm-test.invalid'
						token = pin.get_pin_token(pin_value, ClientPin.PERMISSION.MAKE_CREDENTIAL, bridge_rp)
						bridge_cred = ctap.make_credential(challenge, {'id':bridge_rp,'name':'Manager CM test'}, {'id':b'bridge-user','name':'Bridge'}, [{'type':'public-key','alg':-7}], options={'rk':True}, pin_uv_param=pin.protocol.authenticate(token,challenge), pin_uv_protocol=pin.protocol.VERSION).auth_data.credential_data
						assert bridge_cred is not None
						run_bridge(ctap, pin_value, cm_library, bridge_rp)
						print('C++ HTTP/CM backend selective deletion PASS')
			if cm_library is not None:
				with process(['stdbuf', '-oL', '-eL', str(emulator)], root, env, 'cm-deleted.log') as p:
					with connect(p, root/'cm-deleted.log') as dev:
						ctap = Ctap2(dev)
						pin = ClientPin(ctap)
						token = pin.get_pin_token(pin_value, ClientPin.PERMISSION.GET_ASSERTION, bridge_rp)
						expect_error(CtapError.ERR.NO_CREDENTIALS, lambda: ctap.get_assertion(bridge_rp, challenge, [{'type':'public-key','id':bridge_cred.credential_id}], pin_uv_param=pin.protocol.authenticate(token,challenge), pin_uv_protocol=pin.protocol.VERSION))
						token = pin.get_pin_token(pin_value, ClientPin.PERMISSION.GET_ASSERTION, other_rp)
						result = ctap.get_assertion(other_rp, challenge, [{'type':'public-key','id':retained.credential_id}], pin_uv_param=pin.protocol.authenticate(token,challenge), pin_uv_protocol=pin.protocol.VERSION)
						CoseKey.parse(dict(retained.public_key)).verify(bytes(result.auth_data)+challenge,result.signature)
						print('C++ CM restart/deleted credential rejected and retained signature PASS')
				if 'TPM path unavailable' in (root/'cm-deleted.log').read_text(errors='replace'):
					raise RuntimeError('TPM fallback is not allowed')
			for name in ('emulator.log','restart.log','deleted.log'):
				if 'TPM path unavailable' in (root/name).read_text(errors='replace'):
					raise RuntimeError('TPM fallback is not allowed')
			print('No TPM fallback warning PASS')


def main():
	if not __debug__:
		raise RuntimeError('assertions must be enabled')
	p = argparse.ArgumentParser()
	p.add_argument('--emulator', required=True, type=Path, help='locally built loopback-only emulator')
	p.add_argument('--swtpm', required=True, type=Path)
	p.add_argument('--manager-cm-library', type=Path, help='test-only C++ bridge shared library')
	a = p.parse_args()
	run(a.emulator.resolve(strict=True), a.swtpm.resolve(strict=True), a.manager_cm_library.resolve(strict=True) if a.manager_cm_library else None)


if __name__ == '__main__':
	main()

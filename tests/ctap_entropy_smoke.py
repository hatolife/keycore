#!/usr/bin/env python3
import argparse
import hashlib
import os
from pathlib import Path
import socket
import subprocess
import tempfile
import time
from contextlib import contextmanager
from cryptography.hazmat.primitives.asymmetric import ec
from fido2 import cbor
from fido2.cose import CoseKey
from fido2.ctap import CtapError
from fido2.ctap1 import Ctap1, ApduError
from fido2.ctap2 import ClientPin, CredentialManagement, Ctap2
from fido2.hid import CTAPHID, CtapHidDevice
from fido2.hid.base import CtapHidConnection, HidDescriptor

class Connection(CtapHidConnection):
    def __init__(self):
        self.socket = socket.create_connection(('127.0.0.1', 35962), timeout=5)
    def exact(self, size):
        data = bytearray()
        while len(data) < size:
            part = self.socket.recv(size-len(data))
            if not part: raise EOFError('emulator disconnected')
            data.extend(part)
        return bytes(data)
    def read_packet(self):
        size = int.from_bytes(self.exact(2), 'big')
        assert size == 64
        return self.exact(size)
    def write_packet(self,data):
        self.socket.sendall(len(data).to_bytes(2,'big')+data)
    def close(self): self.socket.close()

@contextmanager
def process(args,root,env,name):
    with (root/name).open('wb') as log:
        p=subprocess.Popen(args,cwd=root,env=env,stdout=log,stderr=subprocess.STDOUT,stdin=subprocess.DEVNULL)
        try: yield p
        finally:
            if p.poll() is None:
                p.terminate()
                try: p.wait(timeout=3)
                except subprocess.TimeoutExpired: p.kill(); p.wait()
            print(f'{name}: {p.returncode}')

def connect(p,log):
    for _ in range(100):
        if p.poll() is not None: raise RuntimeError(log.read_text(errors='replace'))
        text=log.read_text(errors='replace')
        if 'TPM path unavailable' in text: raise RuntimeError('TPM fallback is not allowed')
        if 'SCAN' in text and 'HID server listening on 127.0.0.1:' in text:
            return CtapHidDevice(HidDescriptor('keycore-test',0,0,64,64,'test',None),Connection())
        time.sleep(.05)
    raise RuntimeError('loopback-only emulator not ready: '+log.read_text(errors='replace'))

def expect_error(code,call):
    try: call()
    except CtapError as e: assert e.code==code,(e.code,code)
    else: raise AssertionError('unexpected success')

def vendor_mse(dev,peer):
    # 固定上流のベンダー鍵交換を試験専用の一時鍵で実行する。
    point=peer.public_key().public_numbers()
    key={1:2,3:-25,-1:1,-2:point.x.to_bytes(32,'big'),-3:point.y.to_bytes(32,'big')}
    result=dev.call(0x41,b'\x02'+cbor.encode({1:1,2:{2:key}}))
    assert result
    if result[0]: raise CtapError(result[0])
    response=cbor.decode(result[1:])[1]
    assert response[1]==2 and response[3]==-25 and response[-1]==1
    remote=ec.EllipticCurvePublicNumbers(int.from_bytes(response[-2],'big'),int.from_bytes(response[-3],'big'),ec.SECP256R1()).public_key()
    shared=peer.exchange(ec.ECDH(),remote)
    assert len(shared)==32
    return shared

def vendor_unlock(dev,payload):
    result=dev.call(0x41,b'\x03'+cbor.encode({1:1,2:{1:payload}}))
    assert result
    if result[0]: raise CtapError(result[0])

def vendor_vault(dev,subcommand,params=None,authorization=None):
    arguments={1:subcommand}
    if params is not None: arguments[2]=params
    if authorization is not None:
        protocol,token=authorization
        arguments[3]=protocol.VERSION
        arguments[4]=protocol.authenticate(token,b'\xff'*32+b'\x0d'+bytes([subcommand])+(cbor.encode(params) if params is not None else b''))
    result=dev.call(0x41,b'\x05'+cbor.encode(arguments))
    assert result
    if result[0]: raise CtapError(result[0])
    return cbor.decode(result[1:]) if len(result)>1 else {}

def vault_authorization(dev,pin_value):
    pin=ClientPin(Ctap2(dev))
    return pin.protocol,pin.get_pin_token(pin_value,ClientPin.PERMISSION.AUTHENTICATOR_CFG)

def run(emulator,swtpm,preload):
    for port in (23211,23212,35962):
        with socket.socket() as s: s.bind(('127.0.0.1',port))
    with tempfile.TemporaryDirectory(prefix='keycore-entropy-') as tmp:
        root=Path(tmp); (root/'tpm').mkdir(); (root/'home').mkdir()
        peer=root/'peer.key'
        with peer.open('xb') as f:
            os.fchmod(f.fileno(),0o600)
            f.write(ec.generate_private_key(ec.SECP256R1()).private_numbers().private_value.to_bytes(32,'big'))
        sentinel=root/'fail-rng'
        env=dict(os.environ,HOME=str(root/'home'),PICO_NOVUS_TCTI='swtpm:host=127.0.0.1,port=23211',PICO_NOVUS_TPM_HANDLE='0x81010002',PICO_NOVUS_TPM_PIN='keycore-test-only',PICO_NOVUS_PEER_KEY_FILE=str(peer),PICOKEYS_EMULATION_DISABLE_CCID='1')
        emulator_env=dict(env)
        if preload: emulator_env.update(LD_PRELOAD=str(preload),KEYCORE_TEST_RNG_FAULT=str(sentinel))
        args=[str(swtpm),'socket','--tpm2','--tpmstate','dir='+str(root/'tpm'),'--server','type=tcp,port=23211,bindaddr=127.0.0.1','--ctrl','type=tcp,port=23212,bindaddr=127.0.0.1','--flags','not-need-init,startup-clear']
        rp='keycore-test.invalid'; pin_value='13572468'; challenge=hashlib.sha256(b'keycore test challenge').digest(); app=hashlib.sha256(b'https://keycore-test.invalid').digest()
        args_make=(challenge,{'id':rp,'name':'KeyCore test'},{'id':b'local-test-user','name':'Test'},[{'type':'public-key','alg':-7}])
        with process(args,root,env,'tpm.log') as tpm:
            time.sleep(.2); assert tpm.poll() is None
            if preload:
                with process(['stdbuf','-oL','-eL',str(emulator)],root,emulator_env,'set-pin-fault.log') as p:
                    with connect(p,root/'set-pin-fault.log') as dev:
                        ctap=Ctap2(dev); pin=ClientPin(ctap)
                        assert not ctap.info.options.get('clientPin',False)
                        pin.get_pin_retries()
                        sentinel.touch()
                        try: expect_error(CtapError.ERR.PROCESSING,lambda:pin.set_pin(pin_value))
                        finally: sentinel.unlink()
                        expect_error(CtapError.ERR.PROCESSING,ctap.get_info)
                        print('source fault refuses initial PIN setting PASS')
            with process(['stdbuf','-oL','-eL',str(emulator)],root,emulator_env,'normal.log') as p:
                with connect(p,root/'normal.log') as dev:
                    ctap=Ctap2(dev); assert 'FIDO_2_0' in ctap.info.versions; print('getInfo PASS')
                    assert dev.call(CTAPHID.PING,bytes(range(256))*3)==bytes(range(256))*3; print('fragmented PING PASS')
                    assert not ctap.info.options.get('clientPin',False)
                    pin=ClientPin(ctap); pin.set_pin(pin_value); print('setPIN PASS')
                    expect_error(CtapError.ERR.PIN_INVALID,lambda:pin.get_pin_token('87654321',ClientPin.PERMISSION.GET_ASSERTION,rp)); print('wrong PIN rejected PASS')
                    pin.change_pin(pin_value,'24681357'); expect_error(CtapError.ERR.PIN_INVALID,lambda:pin.get_pin_token(pin_value,ClientPin.PERMISSION.GET_ASSERTION,rp)); pin_value='24681357'; print('PIN change PASS')
                    token=pin.get_pin_token(pin_value,ClientPin.PERMISSION.MAKE_CREDENTIAL,rp); param=pin.protocol.authenticate(token,challenge)
                    result=ctap.make_credential(*args_make,options={'rk':True},pin_uv_param=param,pin_uv_protocol=pin.protocol.VERSION); cred=result.auth_data.credential_data; assert cred is not None; print('makeCredential PASS')
                    token=pin.get_pin_token(pin_value,ClientPin.PERMISSION.MAKE_CREDENTIAL,rp); param=pin.protocol.authenticate(token,challenge)
                    bad=bytes([param[0]^1])+param[1:]; expect_error(CtapError.ERR.PIN_AUTH_INVALID,lambda:ctap.make_credential(*args_make,options={'rk':True},pin_uv_param=bad,pin_uv_protocol=pin.protocol.VERSION)); print('makeCredential bad PIN auth rejected PASS')
                    expect_error(CtapError.ERR.CREDENTIAL_EXCLUDED,lambda:ctap.make_credential(*args_make,exclude_list=[{'type':'public-key','id':cred.credential_id}],options={'rk':True},pin_uv_param=param,pin_uv_protocol=pin.protocol.VERSION)); print('duplicate rejected PASS')
                    u2f=Ctap1(dev); assert u2f.get_version()=='U2F_V2'; reg=u2f.register(challenge,app); reg.verify(app,challenge); print('U2F registration / attestation PASS')
                    if preload:
                        token=pin.get_pin_token(pin_value,ClientPin.PERMISSION.MAKE_CREDENTIAL,rp); param=pin.protocol.authenticate(token,challenge)
                        # 既存の利用者とは異なるIDで登録件数の変化を検出する。
                        fault_args=(challenge,args_make[1],{'id':b'fault-test-user','name':'Fault'},args_make[3])
                        sentinel.touch()
                        try: expect_error(CtapError.ERR.PROCESSING,lambda:ctap.make_credential(*fault_args,options={'rk':True},pin_uv_param=param,pin_uv_protocol=pin.protocol.VERSION))
                        finally: sentinel.unlink()
                        print('source fault refuses MakeCredential PASS')
                        expect_error(CtapError.ERR.PROCESSING,ctap.get_info); print('source fault remains latched after recovery PASS')
                        try: Ctap1(dev).get_version()
                        except ApduError as err: assert err.code==0x6400
                        else: raise AssertionError('U2F available despite source fault')
                        print('source fault refuses U2F dispatcher PASS')
            if preload:
                with process(['stdbuf','-oL','-eL',str(emulator)],root,emulator_env,'update-fault.log') as p:
                    with connect(p,root/'update-fault.log') as dev:
                        ctap=Ctap2(dev); pin=ClientPin(ctap)
                        token=pin.get_pin_token(pin_value,ClientPin.PERMISSION.CREDENTIAL_MGMT)
                        manage=CredentialManagement(ctap,pin.protocol,token)
                        R=CredentialManagement.RESULT
                        assert manage.get_metadata()[R.EXISTING_CRED_COUNT]==1
                        rps=manage.enumerate_rps(); creds=manage.enumerate_creds(rps[0][R.RP_ID_HASH]); assert len(creds)==1
                        assert creds[0][R.CREDENTIAL_ID]['id']==cred.credential_id
                        original_user=dict(creds[0][R.USER])
                        updated_user=dict(original_user,name='Fault update',displayName='Fault update')
                        sentinel.touch()
                        try: expect_error(CtapError.ERR.PROCESSING,lambda:manage.update_user_info(creds[0][R.CREDENTIAL_ID],updated_user))
                        finally: sentinel.unlink()
                        expect_error(CtapError.ERR.PROCESSING,ctap.get_info)
                        print('source fault refuses user information update PASS')
                with process(['stdbuf','-oL','-eL',str(emulator)],root,emulator_env,'delete-fault.log') as p:
                    with connect(p,root/'delete-fault.log') as dev:
                        ctap=Ctap2(dev); pin=ClientPin(ctap)
                        token=pin.get_pin_token(pin_value,ClientPin.PERMISSION.CREDENTIAL_MGMT)
                        manage=CredentialManagement(ctap,pin.protocol,token)
                        R=CredentialManagement.RESULT
                        assert manage.get_metadata()[R.EXISTING_CRED_COUNT]==1
                        rps=manage.enumerate_rps(); creds=manage.enumerate_creds(rps[0][R.RP_ID_HASH]); assert len(creds)==1
                        assert creds[0][R.CREDENTIAL_ID]['id']==cred.credential_id
                        assert dict(creds[0][R.USER])==original_user
                        print('restart preserves user information after source fault PASS')
                        sentinel.touch()
                        try: expect_error(CtapError.ERR.PROCESSING,lambda:manage.delete_cred(creds[0][R.CREDENTIAL_ID]))
                        finally: sentinel.unlink()
                        print('source fault refuses deletion before persistent change PASS')
                        expect_error(CtapError.ERR.PROCESSING,ctap.get_info)
                with process(['stdbuf','-oL','-eL',str(emulator)],root,emulator_env,'pin-change-fault.log') as p:
                    with connect(p,root/'pin-change-fault.log') as dev:
                        ctap=Ctap2(dev); pin=ClientPin(ctap)
                        # 鍵共有の初期化を先に済ませ、PIN変更処理中の必須再シードで故障させる。
                        pin.get_pin_token(pin_value,ClientPin.PERMISSION.GET_ASSERTION,rp)
                        sentinel.touch()
                        try: expect_error(CtapError.ERR.PROCESSING,lambda:pin.change_pin(pin_value,'98765432'))
                        finally: sentinel.unlink()
                        expect_error(CtapError.ERR.PROCESSING,ctap.get_info)
                        print('source fault refuses PIN change PASS')
                with process(['stdbuf','-oL','-eL',str(emulator)],root,emulator_env,'reset-fault.log') as p:
                    with connect(p,root/'reset-fault.log') as dev:
                        ctap=Ctap2(dev); pin=ClientPin(ctap)
                        token=pin.get_pin_token(pin_value,ClientPin.PERMISSION.CREDENTIAL_MGMT)
                        manage=CredentialManagement(ctap,pin.protocol,token)
                        assert manage.get_metadata()[CredentialManagement.RESULT.EXISTING_CRED_COUNT]==1
                        print('restart preserves old PIN after source fault PASS')
                        sentinel.touch()
                        try: expect_error(CtapError.ERR.PROCESSING,ctap.reset)
                        finally: sentinel.unlink()
                        expect_error(CtapError.ERR.PROCESSING,ctap.get_info)
                        print('source fault refuses Reset before erase PASS')
                # 再起動後に既存署名・件数・削除が成功することを下の試験で確認する。
            with process(['stdbuf','-oL','-eL',str(emulator)],root,emulator_env,'restart.log') as p:
                with connect(p,root/'restart.log') as dev:
                    ctap=Ctap2(dev); pin=ClientPin(ctap); challenge=hashlib.sha256(b'keycore restart challenge').digest(); desc=[{'type':'public-key','id':cred.credential_id}]
                    token=pin.get_pin_token(pin_value,ClientPin.PERMISSION.GET_ASSERTION,rp); param=pin.protocol.authenticate(token,challenge); bad=bytes([param[0]^1])+param[1:]; expect_error(CtapError.ERR.PIN_AUTH_INVALID,lambda:ctap.get_assertion(rp,challenge,desc,pin_uv_param=bad,pin_uv_protocol=pin.protocol.VERSION)); print('getAssertion bad PIN auth rejected PASS')
                    other='other-keycore-test.invalid'; token=pin.get_pin_token(pin_value,ClientPin.PERMISSION.GET_ASSERTION,other); expect_error(CtapError.ERR.NO_CREDENTIALS,lambda:ctap.get_assertion(other,challenge,desc,pin_uv_param=pin.protocol.authenticate(token,challenge),pin_uv_protocol=pin.protocol.VERSION)); print('wrong RP rejected PASS')
                    token=pin.get_pin_token(pin_value,ClientPin.PERMISSION.GET_ASSERTION,rp); result=ctap.get_assertion(rp,challenge,desc,pin_uv_param=pin.protocol.authenticate(token,challenge),pin_uv_protocol=pin.protocol.VERSION); CoseKey.parse(dict(cred.public_key)).verify(bytes(result.auth_data)+challenge,result.signature); print('restart/getAssertion signature PASS')
                    u2f=Ctap1(dev); sig=u2f.authenticate(challenge,app,reg.key_handle); sig.verify(app,challenge,reg.public_key); assert sig.user_presence&1; print('restart/U2F signature PASS')
                    try: u2f.authenticate(challenge,hashlib.sha256(b'wrong app').digest(),reg.key_handle)
                    except ApduError as err: assert err.code==0x6a80
                    else: raise AssertionError('wrong app accepted')
                    print('U2F wrong app rejected PASS')
                    token=pin.get_pin_token(pin_value,ClientPin.PERMISSION.CREDENTIAL_MGMT); manage=CredentialManagement(ctap,pin.protocol,token); R=CredentialManagement.RESULT; assert manage.get_metadata()[R.EXISTING_CRED_COUNT]==1; rps=manage.enumerate_rps(); assert len(rps)==1 and rps[0][R.RP]['id']==rp; creds=manage.enumerate_creds(rps[0][R.RP_ID_HASH]); assert len(creds)==1 and creds[0][R.CREDENTIAL_ID]['id']==cred.credential_id; print('credential enumeration PASS')
                    # 正常系でも同じ更新操作が成功することを確認し、故障試験の偽陽性を防ぐ。
                    descriptor=creds[0][R.CREDENTIAL_ID]
                    updated_user=dict(creds[0][R.USER],name='Updated',displayName='Updated')
                    manage.update_user_info(descriptor,updated_user)
                    updated_creds=manage.enumerate_creds(rps[0][R.RP_ID_HASH]); assert len(updated_creds)==1
                    assert updated_creds[0][R.CREDENTIAL_ID]['id']==cred.credential_id
                    assert updated_creds[0][R.USER]['id']==updated_user['id'] and updated_creds[0][R.USER]['name']=='Updated'
                    print('credential user information update PASS')
                    manage.delete_cred(descriptor); assert manage.get_metadata()[R.EXISTING_CRED_COUNT]==0; print('credential deletion PASS')
            with process(['stdbuf','-oL','-eL',str(emulator)],root,emulator_env,'deleted.log') as p:
                with connect(p,root/'deleted.log') as dev:
                    ctap=Ctap2(dev); pin=ClientPin(ctap); token=pin.get_pin_token(pin_value,ClientPin.PERMISSION.GET_ASSERTION,rp); expect_error(CtapError.ERR.NO_CREDENTIALS,lambda:ctap.get_assertion(rp,challenge,desc,pin_uv_param=pin.protocol.authenticate(token,challenge),pin_uv_protocol=pin.protocol.VERSION)); print('restart/deleted credential rejected PASS')
            with process(['stdbuf','-oL','-eL',str(emulator)],root,emulator_env,'reset-success.log') as p:
                with connect(p,root/'reset-success.log') as dev:
                    ctap=Ctap2(dev); pin=ClientPin(ctap)
                    token=pin.get_pin_token(pin_value,ClientPin.PERMISSION.MAKE_CREDENTIAL,rp)
                    result=ctap.make_credential(challenge,*args_make[1:],options={'rk':True},pin_uv_param=pin.protocol.authenticate(token,challenge),pin_uv_protocol=pin.protocol.VERSION)
                    reset_cred=result.auth_data.credential_data; assert reset_cred is not None
                    ctap.reset()
                    ctap=Ctap2(dev); assert not ctap.info.options.get('clientPin',False)
                    pin=ClientPin(ctap); pin.set_pin(pin_value)
                    token=pin.get_pin_token(pin_value,ClientPin.PERMISSION.CREDENTIAL_MGMT)
                    assert CredentialManagement(ctap,pin.protocol,token).get_metadata()[CredentialManagement.RESULT.EXISTING_CRED_COUNT]==0
                    u2f=Ctap1(dev)
                    try: u2f.authenticate(challenge,app,reg.key_handle)
                    except ApduError as err: assert err.code==0x6a80
                    else: raise AssertionError('old U2F credential accepted after reset')
                    new_reg=u2f.register(challenge,app); new_reg.verify(app,challenge)
                    print('Reset clears credentials and permits new registration PASS')
            with process(['stdbuf','-oL','-eL',str(emulator)],root,emulator_env,'reset-restart.log') as p:
                with connect(p,root/'reset-restart.log') as dev:
                    ctap=Ctap2(dev); pin=ClientPin(ctap)
                    token=pin.get_pin_token(pin_value,ClientPin.PERMISSION.GET_ASSERTION,rp)
                    expect_error(CtapError.ERR.NO_CREDENTIALS,lambda:ctap.get_assertion(rp,challenge,[{'type':'public-key','id':reset_cred.credential_id}],pin_uv_param=pin.protocol.authenticate(token,challenge),pin_uv_protocol=pin.protocol.VERSION))
                    u2f=Ctap1(dev); sig=u2f.authenticate(challenge,app,new_reg.key_handle); sig.verify(app,challenge,new_reg.public_key)
                    print('Reset/new key survives restart and old credential remains rejected PASS')
            if preload:
                with process(['stdbuf','-oL','-eL',str(emulator)],root,emulator_env,'retry-fault.log') as p:
                    with connect(p,root/'retry-fault.log') as dev:
                        ctap=Ctap2(dev); pin=ClientPin(ctap)
                        for remaining in (7,6):
                            expect_error(CtapError.ERR.PIN_INVALID,lambda:pin.get_pin_token('87654321',ClientPin.PERMISSION.GET_ASSERTION,rp))
                            assert pin.get_pin_retries()[0]==remaining
                        sentinel.touch()
                        try: expect_error(CtapError.ERR.PROCESSING,lambda:pin.get_pin_token('87654321',ClientPin.PERMISSION.GET_ASSERTION,rp))
                        finally: sentinel.unlink()
                        expect_error(CtapError.ERR.PROCESSING,ctap.get_info)
                        print('third wrong PIN with source fault refuses authentication PASS')
                with process(['stdbuf','-oL','-eL',str(emulator)],root,emulator_env,'retry-restart.log') as p:
                    with connect(p,root/'retry-restart.log') as dev:
                        ctap=Ctap2(dev); pin=ClientPin(ctap)
                        retries,power_cycle=pin.get_pin_retries()
                        assert retries==5 and power_cycle is True,(retries,power_cycle)
                        pin.get_pin_token(pin_value,ClientPin.PERMISSION.GET_ASSERTION,rp)
                        retries,power_cycle=pin.get_pin_retries()
                        assert retries==8 and not power_cycle
                        print('PIN lock and retry count survive source fault and restart PASS')
            # 同一の鍵交換操作の正常・故障・再起動後の回復を実CTAP経路で検証する。
            mse_peer=ec.generate_private_key(ec.SECP256R1())
            with process(['stdbuf','-oL','-eL',str(emulator)],root,emulator_env,'mse-normal.log') as p:
                with connect(p,root/'mse-normal.log') as dev:
                    vendor_mse(dev,mse_peer)
                    print('vendor MSE key agreement PASS')
                    expect_error(CtapError.ERR.INVALID_PARAMETER,lambda:vendor_unlock(dev,b'\x00'))
                    expect_error(CtapError.ERR.NOT_ALLOWED,lambda:vendor_unlock(dev,b'\x00'*48))
                    vendor_mse(dev,mse_peer)
                    expect_error(CtapError.ERR.INVALID_PARAMETER,lambda:vendor_unlock(dev,b'\x00'*48))
                    expect_error(CtapError.ERR.NOT_ALLOWED,lambda:vendor_unlock(dev,b'\x00'*48))
                    print('vendor UNLOCK malformed length and invalid tag consume MSE session PASS')
            if preload:
                with process(['stdbuf','-oL','-eL',str(emulator)],root,emulator_env,'mse-fault.log') as p:
                    with connect(p,root/'mse-fault.log') as dev:
                        ctap=Ctap2(dev)
                        sentinel.touch()
                        try: expect_error(CtapError.ERR.PROCESSING,lambda:vendor_mse(dev,mse_peer))
                        finally: sentinel.unlink()
                        expect_error(CtapError.ERR.PROCESSING,ctap.get_info)
                        print('vendor MSE refuses mandatory reseed failure and latches fault PASS')
                with process(['stdbuf','-oL','-eL',str(emulator)],root,emulator_env,'mse-restart.log') as p:
                    with connect(p,root/'mse-restart.log') as dev:
                        vendor_mse(dev,mse_peer)
                        print('vendor MSE restart recovery PASS')
            # Vault登録の開始・失敗・回復は固定上流の実CTAPコマンドを使用する。
            with process(['stdbuf','-oL','-eL',str(emulator)],root,emulator_env,'vault-normal.log') as p:
                with connect(p,root/'vault-normal.log') as dev:
                    authorization=vault_authorization(dev,pin_value)
                    assert not vendor_vault(dev,1)[4]
                    expect_error(CtapError.ERR.PUAT_REQUIRED,lambda:vendor_vault(dev,2))
                    first=vendor_vault(dev,2,authorization=authorization)
                    assert len(first[1])==56 and len(first[2])==32
                    expect_error(CtapError.ERR.INTEGRITY_FAILURE,lambda:vendor_vault(dev,3,{1:b'\x00'},authorization))
                    assert not vendor_vault(dev,1)[4]
                    second=vendor_vault(dev,2,authorization=authorization)
                    assert len(second[1])==56 and len(second[2])==32 and second!=first
                    print('vault enrollment begins, rejects invalid finish and preserves empty storage PASS')
            if preload:
                with process(['stdbuf','-oL','-eL',str(emulator)],root,emulator_env,'vault-fault.log') as p:
                    with connect(p,root/'vault-fault.log') as dev:
                        authorization=vault_authorization(dev,pin_value)
                        sentinel.touch()
                        try: expect_error(CtapError.ERR.PROCESSING,lambda:vendor_vault(dev,2,authorization=authorization))
                        finally: sentinel.unlink()
                        expect_error(CtapError.ERR.PROCESSING,lambda:vendor_vault(dev,1))
                        print('vault enrollment refuses mandatory reseed failure and latches fault PASS')
                with process(['stdbuf','-oL','-eL',str(emulator)],root,emulator_env,'vault-restart.log') as p:
                    with connect(p,root/'vault-restart.log') as dev:
                        assert not vendor_vault(dev,1)[4]
                        authorization=vault_authorization(dev,pin_value)
                        third=vendor_vault(dev,2,authorization=authorization)
                        assert len(third[1])==56 and len(third[2])==32
                        expect_error(CtapError.ERR.INTEGRITY_FAILURE,lambda:vendor_vault(dev,3,{1:b'\x00'},authorization))
                        print('vault enrollment restart recovery PASS')
            logs=['normal.log','restart.log','deleted.log','reset-success.log','reset-restart.log','mse-normal.log','vault-normal.log']
            if preload: logs.extend(['set-pin-fault.log','update-fault.log','delete-fault.log','pin-change-fault.log','reset-fault.log','retry-fault.log','retry-restart.log','mse-fault.log','mse-restart.log','vault-fault.log','vault-restart.log'])
            for name in logs: assert 'TPM path unavailable' not in (root/name).read_text(errors='replace')
            print('No TPM fallback warning PASS')

if __name__=='__main__':
    assert __debug__
    p=argparse.ArgumentParser(); p.add_argument('--emulator',type=Path,required=True);p.add_argument('--swtpm',type=Path,required=True);p.add_argument('--preload',type=Path); a=p.parse_args(); run(a.emulator.resolve(strict=True),a.swtpm.resolve(strict=True),a.preload.resolve(strict=True) if a.preload else None)

#!/usr/bin/env python3
"""実CTAPで外部認証CSR・旧外部鍵の拒否境界を検証する。"""
import argparse
import os
import socket
import tempfile
import time
from pathlib import Path
from cryptography import x509
from cryptography.hazmat.primitives import hashes, serialization
from cryptography.hazmat.primitives.asymmetric import ec
from cryptography.hazmat.primitives.ciphers.aead import ChaCha20Poly1305
from cryptography.hazmat.primitives.kdf.hkdf import HKDF
from fido2 import cbor
from fido2.ctap import CtapError
from fido2.ctap2 import Ctap2, ClientPin
from ctap_entropy_smoke import process, connect, expect_error


def vendor(dev, sub, params):
    response = dev.call(0x41,bytes([sub])+cbor.encode(params))
    assert response
    if response[0]: raise CtapError(response[0])
    return cbor.decode(response[1:]) if len(response)>1 else {}


def encrypted_test_key(dev):
    # 試験専用の一時鍵と正しい認証タグを生成する。実利用の鍵は使用しない。
    peer = ec.generate_private_key(ec.SECP256R1())
    p = peer.public_key().public_numbers()
    cose = {1:2,3:-25,-1:1,-2:p.x.to_bytes(32,'big'),-3:p.y.to_bytes(32,'big')}
    response = vendor(dev,2,{1:1,2:{2:cose}})[1]
    remote = ec.EllipticCurvePublicNumbers(int.from_bytes(response[-2],'big'),int.from_bytes(response[-3],'big'),ec.SECP256R1()).public_key()
    aad = peer.public_key().public_bytes(serialization.Encoding.X962,serialization.PublicFormat.UncompressedPoint)
    key = HKDF(algorithm=hashes.SHA256(),length=44,salt=None,info=aad).derive(peer.exchange(ec.ECDH(),remote))
    return ChaCha20Poly1305(key[12:]).encrypt(key[:12],os.urandom(32),aad)


def csr(dev):
    request = x509.load_der_x509_csr(vendor(dev,4,{1:1})[1])
    assert request.is_signature_valid
    return request.public_key().public_bytes(serialization.Encoding.DER,serialization.PublicFormat.SubjectPublicKeyInfo)


def run(emulator,swtpm,preload):
    for port in (23211,23212,35962):
        with socket.socket() as sock: sock.bind(('127.0.0.1',port))
    with tempfile.TemporaryDirectory(prefix='keycore-vendor-entropy-') as tmp:
        root = Path(tmp); (root/'tpm').mkdir(); (root/'home').mkdir()
        peer = root/'peer.key'
        with peer.open('xb') as f:
            os.fchmod(f.fileno(),0o600)
            f.write(ec.generate_private_key(ec.SECP256R1()).private_numbers().private_value.to_bytes(32,'big'))
        sentinel = root/'fail-rng'; pin_value = '13572468'
        env = dict(os.environ,HOME=str(root/'home'),PICO_NOVUS_TCTI='swtpm:host=127.0.0.1,port=23211',PICO_NOVUS_TPM_HANDLE='0x81010002',PICO_NOVUS_TPM_PIN='keycore-test-only',PICO_NOVUS_PEER_KEY_FILE=str(peer),PICOKEYS_EMULATION_DISABLE_CCID='1')
        eenv = dict(env,LD_PRELOAD=str(preload),KEYCORE_TEST_RNG_FAULT=str(sentinel))
        args = [str(swtpm),'socket','--tpm2','--tpmstate','dir='+str(root/'tpm'),'--server','type=tcp,port=23211,bindaddr=127.0.0.1','--ctrl','type=tcp,port=23212,bindaddr=127.0.0.1','--flags','not-need-init,startup-clear']
        def launch(name): return process(['stdbuf','-oL','-eL',str(emulator)],root,eenv,name)
        def authorize(dev):
            ctap = Ctap2(dev); pin = ClientPin(ctap)
            token = pin.get_pin_token(pin_value,ClientPin.PERMISSION.AUTHENTICATOR_CFG)
            return ctap,pin,token
        def enable(ctap,pin,token,payload):
            params = {1:0x00043f56b34285e2,2:payload}
            mac = pin.protocol.authenticate(token,b'\xff'*32+b'\x0d\xff'+cbor.encode(params))
            ctap.config(0xff,params,pin.protocol.VERSION,mac)
        with process(args,root,env,'tpm.log') as tpm:
            time.sleep(.2); assert tpm.poll() is None
            with launch('normal.log') as p:
                with connect(p,root/'normal.log') as dev:
                    expect_error(CtapError.ERR.NOT_ALLOWED,lambda:vendor(dev,1,{1:2,2:{1:os.urandom(60)}}))
                    ClientPin(Ctap2(dev)).set_pin(pin_value)
                    ctap,pin,token = authorize(dev)
                    first = csr(dev); assert csr(dev)==first
                    print('CSR valid signature and stable public key PASS')
                    payload = encrypted_test_key(dev)
                    expect_error(CtapError.ERR.NOT_ALLOWED,lambda:enable(ctap,pin,token,payload))
                    expect_error(CtapError.ERR.NOT_ALLOWED,lambda:vendor(dev,3,{1:1,2:{1:payload}}))
                    expect_error(CtapError.ERR.NOT_ALLOWED,lambda:vendor(dev,1,{1:2,2:{1:os.urandom(60)}}))
                    print('External key cannot downgrade new PIN storage; rejected enable consumes MSE PASS')
                    payload = encrypted_test_key(dev)
                    expect_error(CtapError.ERR.INTEGRITY_FAILURE,lambda:vendor(dev,3,{1:1,2:{1:payload}}))
                    expect_error(CtapError.ERR.NOT_ALLOWED,lambda:vendor(dev,3,{1:1,2:{1:payload}}))
                    print('Valid MSE ciphertext without enrolled external key is rejected and consumed PASS')
                    sentinel.touch()
                    try: expect_error(CtapError.ERR.PROCESSING,lambda:csr(dev))
                    finally: sentinel.unlink()
                    expect_error(CtapError.ERR.PROCESSING,ctap.get_info)
                    print('CSR mandatory reseed failure refused and latched PASS')
            with launch('restart.log') as p:
                with connect(p,root/'restart.log') as dev:
                    authorize(dev); assert csr(dev)==first
                    print('CSR restart preserves public key PASS')
            for log in root.glob('*.log'):
                assert 'TPM path unavailable' not in log.read_text(errors='replace')


if __name__=='__main__':
    assert __debug__
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('emulator',type=Path); parser.add_argument('swtpm',type=Path); parser.add_argument('preload',type=Path)
    a = parser.parse_args()
    run(*(p.resolve(strict=True) for p in (a.emulator,a.swtpm,a.preload)))

#!/usr/bin/env python3
"""隔離版Vaultをホスト専用CAと一時資格情報で検証する。"""
import argparse
import hashlib
import os
import re
import runpy
import socket
import tempfile
import time
from datetime import datetime, timedelta, timezone
from pathlib import Path
from cryptography import x509
from cryptography.x509.oid import NameOID
from cryptography.hazmat.primitives import hashes, serialization
from cryptography.hazmat.primitives.asymmetric import ec, x448
from cryptography.hazmat.primitives.ciphers.aead import AESGCM
from cryptography.hazmat.primitives.kdf.hkdf import HKDF
from ctap_entropy_smoke import process, connect, vendor_vault, vault_authorization, expect_error
from fido2.ctap import CtapError
from fido2.ctap2 import Ctap2, ClientPin, CredentialManagement
from fido2.cose import CoseKey

DEVICE_ID = 'keycore-vault-local-test'
SERIAL = hashlib.sha256(DEVICE_ID.encode()).digest()[:16].hex().upper()
DOMAIN = b'PicoKeys Vault enrollment v1'
GUARD = '#ifndef ENABLE_EMULATION\n#error "Vault test fixture must never be built into firmware"\n#endif\n'


def prepare(source, stage, fixture):
    # 元の固定上流と通常製品には変更を加えず、新しいホスト専用コピーを作る。
    assert '# KeyCore isolated entropy evaluation' in (source/'CMakeLists.txt').read_text()
    assert not stage.exists() and not fixture.exists()
    runpy.run_path(str(Path(__file__).resolve().parents[1]/'scripts/prepare-host-emulator.py'))['prepare'](source, stage, True)
    fixture.mkdir(mode=0o700)
    now = datetime.now(timezone.utc)
    def builder(subject, issuer, public):
        return x509.CertificateBuilder().subject_name(subject).issuer_name(issuer).public_key(public).serial_number(x509.random_serial_number()).not_valid_before(now-timedelta(days=1)).not_valid_after(now+timedelta(days=1))
    def ca(name):
        key = ec.generate_private_key(ec.SECP256R1())
        subject = x509.Name([x509.NameAttribute(NameOID.COMMON_NAME, name)])
        cert = builder(subject, subject, key.public_key()).add_extension(x509.BasicConstraints(ca=True,path_length=0),True).add_extension(x509.KeyUsage(False,False,False,False,False,True,True,False,False),True).sign(key,hashes.SHA256())
        return key, cert
    root, root_cert = ca('KeyCore host-only test CA')
    other, other_cert = ca('KeyCore untrusted test CA')
    key = x448.X448PrivateKey.generate()
    subject = x509.Name([x509.NameAttribute(NameOID.COMMON_NAME,'KeyCore test leaf')])
    for name, signer, issuer, serial in [('leaf',root,root_cert,SERIAL),('wrong-serial',root,root_cert,'WRONG'),('untrusted',other,other_cert,SERIAL)]:
        cert = builder(subject,issuer.subject,key.public_key()).add_extension(x509.BasicConstraints(ca=False,path_length=None),True).add_extension(x509.SubjectAlternativeName([x509.DNSName(serial)]),False).sign(signer,hashes.SHA256())
        (fixture/(name+'.der')).write_bytes(cert.public_bytes(serialization.Encoding.DER))
    with (fixture/'leaf.key').open('xb') as f:
        os.fchmod(f.fileno(),0o600)
        f.write(key.private_bytes(serialization.Encoding.Raw,serialization.PrivateFormat.Raw,serialization.NoEncryption()))
    der = root_cert.public_bytes(serialization.Encoding.DER)
    (fixture/'ca.der').write_bytes(der)
    path = stage/'src/fido/vault.c'
    text = path.read_text()
    pattern = r'static const uint8_t picokeys_vault_ca_der\[\] = \{.*?\n\};'
    replacement = GUARD+'static const uint8_t picokeys_vault_ca_der[] = {\n'+','.join(hex(x) for x in der)+'\n};'
    text, n = re.subn(pattern,lambda _:replacement,text,flags=re.S)
    assert n==1
    path.write_text(text)
    path = stage/'pico-keys-sdk/src/serial.c'
    path.write_text(GUARD+'#define __FOR_CI 1\n'+path.read_text())


def run(emulator, swtpm, preload, fixture):
    # テストCAを含まない製品バイナリに試験を送信しない。
    assert (fixture/'ca.der').read_bytes() in emulator.read_bytes()
    leaf = x448.X448PrivateKey.from_private_bytes((fixture/'leaf.key').read_bytes())
    public = leaf.public_key().public_bytes(serialization.Encoding.Raw,serialization.PublicFormat.Raw)
    vault_key = os.urandom(32)
    vault_id = hashlib.sha256(b'PicoKeys Vault ID v1'+vault_key).digest()
    def packet(start, name='leaf'):
        certificate = (fixture/(name+'.der')).read_bytes()
        info = DOMAIN+start[2]+public+start[1]
        shared = leaf.exchange(x448.X448PublicKey.from_public_bytes(start[1]))
        key = HKDF(algorithm=hashes.SHA256(),length=32,salt=None,info=info).derive(shared)
        nonce = os.urandom(12)
        return len(certificate).to_bytes(2,'big')+certificate+nonce+AESGCM(key).encrypt(nonce,vault_key,info)
    for port in (23211,23212,35962):
        with socket.socket() as s: s.bind(('127.0.0.1',port))
    with tempfile.TemporaryDirectory(prefix='keycore-vault-roundtrip-') as tmp:
        root = Path(tmp); (root/'tpm').mkdir(); (root/'home').mkdir()
        peer = root/'peer.key'
        with peer.open('xb') as f:
            os.fchmod(f.fileno(),0o600)
            f.write(ec.generate_private_key(ec.SECP256R1()).private_numbers().private_value.to_bytes(32,'big'))
        sentinel = root/'fail-rng'
        env = dict(os.environ,HOME=str(root/'home'),PICO_HSM_CI_DEVICE_ID=DEVICE_ID,PICO_NOVUS_TCTI='swtpm:host=127.0.0.1,port=23211',PICO_NOVUS_TPM_HANDLE='0x81010002',PICO_NOVUS_TPM_PIN='keycore-test-only',PICO_NOVUS_PEER_KEY_FILE=str(peer),PICOKEYS_EMULATION_DISABLE_CCID='1')
        eenv = dict(env,LD_PRELOAD=str(preload),KEYCORE_TEST_RNG_FAULT=str(sentinel))
        args = [str(swtpm),'socket','--tpm2','--tpmstate','dir='+str(root/'tpm'),'--server','type=tcp,port=23211,bindaddr=127.0.0.1','--ctrl','type=tcp,port=23212,bindaddr=127.0.0.1','--flags','not-need-init,startup-clear']
        pin_value = '13572468'; rp = 'keycore-test.invalid'; challenge = os.urandom(32)
        def launch(name): return process(['stdbuf','-oL','-eL',str(emulator)],root,eenv,name)
        def auth(dev): return vault_authorization(dev,pin_value)
        def manage(dev):
            pin = ClientPin(Ctap2(dev))
            return CredentialManagement(Ctap2(dev),pin.protocol,pin.get_pin_token(pin_value,ClientPin.PERMISSION.CREDENTIAL_MGMT))
        def count(dev): return manage(dev).get_metadata()[CredentialManagement.RESULT.EXISTING_CRED_COUNT]
        def begin(dev,a): return vendor_vault(dev,2,authorization=a)
        def fail(dev,a,sub,params):
            ctap = Ctap2(dev)
            sentinel.touch()
            try: expect_error(CtapError.ERR.PROCESSING,lambda:vendor_vault(dev,sub,params,a))
            finally: sentinel.unlink()
            expect_error(CtapError.ERR.PROCESSING,ctap.get_info)
        with process(args,root,env,'tpm.log') as tpm:
            time.sleep(.2); assert tpm.poll() is None
            with launch('enroll-fault.log') as p:
                with connect(p,root/'enroll-fault.log') as dev:
                    ClientPin(Ctap2(dev)).set_pin(pin_value)
                    a = auth(dev)
                    for name in ('wrong-serial','untrusted'):
                        payload = packet(begin(dev,a),name)
                        expect_error(CtapError.ERR.INTEGRITY_FAILURE,lambda:vendor_vault(dev,3,{1:payload},a))
                        assert not vendor_vault(dev,1)[4]
                    print('Vault wrong SAN and untrusted CA rejected PASS')
                    payload = packet(begin(dev,a)); bad = payload[:-1]+bytes([payload[-1]^1])
                    expect_error(CtapError.ERR.INTEGRITY_FAILURE,lambda:vendor_vault(dev,3,{1:bad},a))
                    assert not vendor_vault(dev,1)[4]
                    print('Vault invalid enrollment tag rejected PASS')
                    fail(dev,a,3,{1:packet(begin(dev,a))})
                    print('Vault enrollment storage reseed fault rejected PASS')
            with launch('enroll.log') as p:
                with connect(p,root/'enroll.log') as dev:
                    assert not vendor_vault(dev,1)[4]
                    a = auth(dev); assert vendor_vault(dev,3,{1:packet(begin(dev,a))},a)[1]==vault_id
                    assert vendor_vault(dev,1)[1]==vault_id
                    print('Vault valid enrollment after source fault PASS')
                    ctap = Ctap2(dev); pin = ClientPin(ctap)
                    token = pin.get_pin_token(pin_value,ClientPin.PERMISSION.MAKE_CREDENTIAL,rp)
                    result = ctap.make_credential(challenge,{'id':rp,'name':'Test'},{'id':b'test','name':'Test'},[{'type':'public-key','alg':-7}],options={'rk':True},pin_uv_param=pin.protocol.authenticate(token,challenge),pin_uv_protocol=pin.protocol.VERSION)
                    cred = result.auth_data.credential_data; assert cred is not None
                    a = auth(dev); blobs = []
                    for alg in range(1,5):
                        first = vendor_vault(dev,4,{1:cred.credential_id,3:alg},a)[1]
                        second = vendor_vault(dev,4,{1:cred.credential_id,3:alg},a)[1]
                        assert first!=second and first[:86]==second[:86]
                        assert first[86:98]!=second[86:98]
                        blobs.append(first)
                    print('Vault four algorithms export with fresh nonces PASS')
                    fail(dev,a,4,{1:cred.credential_id,3:1})
                    print('Vault export source fault rejected PASS')
            with launch('import-fault.log') as p:
                with connect(p,root/'import-fault.log') as dev:
                    assert count(dev)==1
                    manage(dev).delete_cred({'type':'public-key','id':cred.credential_id}); assert count(dev)==0
                    fail(dev,auth(dev),5,{1:blobs[0]})
                    print('Vault import source fault rejected PASS')
            with launch('restart.log') as p:
                with connect(p,root/'restart.log') as dev:
                    assert count(dev)==0; a = auth(dev); assert vendor_vault(dev,1)[1]==vault_id
                    for blob in blobs:
                        bad = blob[:-1]+bytes([blob[-1]^1])
                        expect_error(CtapError.ERR.INTEGRITY_FAILURE,lambda:vendor_vault(dev,5,{1:bad},a))
                        assert count(dev)==0; a = auth(dev)
                        vendor_vault(dev,5,{1:blob},a)
                        m = manage(dev); R = CredentialManagement.RESULT
                        assert m.get_metadata()[R.EXISTING_CRED_COUNT]==1
                        cs = m.enumerate_creds(m.enumerate_rps()[0][R.RP_ID_HASH]); assert len(cs)==1
                        desc = cs[0][R.CREDENTIAL_ID]; pin = ClientPin(Ctap2(dev))
                        token = pin.get_pin_token(pin_value,ClientPin.PERMISSION.GET_ASSERTION,rp)
                        result = Ctap2(dev).get_assertion(rp,challenge,[desc],pin_uv_param=pin.protocol.authenticate(token,challenge),pin_uv_protocol=pin.protocol.VERSION)
                        CoseKey.parse(dict(cred.public_key)).verify(bytes(result.auth_data)+challenge,result.signature)
                        manage(dev).delete_cred(desc); assert count(dev)==0; a = auth(dev)
                    print('Vault four algorithms tamper rejection, import and restored signature PASS')
                    vendor_vault(dev,6,authorization=a); assert not vendor_vault(dev,1)[4]
                    print('Vault unenrollment PASS')
            for log in root.glob('*.log'):
                assert 'TPM path unavailable' not in log.read_text(errors='replace')


if __name__=='__main__':
    assert __debug__
    parser = argparse.ArgumentParser(description=__doc__)
    commands = parser.add_subparsers(dest='command',required=True)
    p = commands.add_parser('prepare'); p.add_argument('source',type=Path); p.add_argument('stage',type=Path); p.add_argument('fixture',type=Path)
    p = commands.add_parser('run'); p.add_argument('emulator',type=Path); p.add_argument('swtpm',type=Path); p.add_argument('preload',type=Path); p.add_argument('fixture',type=Path)
    a = parser.parse_args()
    if a.command=='prepare': prepare(a.source.resolve(strict=True),a.stage.resolve(),a.fixture.resolve())
    else: run(*(p.resolve(strict=True) for p in (a.emulator,a.swtpm,a.preload,a.fixture)))

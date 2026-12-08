#!/usr/bin/env python3
"""固定上流の救済APDUをローカル試験専用CCIDで検証する。"""
import argparse
import hashlib
import os
import socket
import tempfile
import time
from contextlib import contextmanager
from pathlib import Path
from cryptography.hazmat.primitives import hashes
from cryptography.hazmat.primitives.asymmetric import ec, utils
from ctap_entropy_smoke import process


class RescueConnection:
    def __init__(self, sock):
        self.sock = sock
        self.sock.settimeout(5)

    def exact(self, size):
        result = bytearray()
        while len(result) < size:
            data = self.sock.recv(size-len(result))
            if not data:
                raise EOFError('CCID disconnected')
            result.extend(data)
        return bytes(result)

    def call(self, apdu, expected=0x9000):
        self.sock.sendall(len(apdu).to_bytes(2, 'big') + apdu)
        size = int.from_bytes(self.exact(2), 'big')
        assert 2 <= size <= 2048
        response = self.exact(size)
        assert int.from_bytes(response[-2:], 'big') == expected, response[-2:].hex()
        if expected != 0x9000:
            assert len(response) == 2
        return response[:-2]

    def select(self):
        self.call(bytes.fromhex('00a4040008a0583fc19b7e4f2100'))

    def public_key(self, expected=0x9000):
        return self.call(bytes.fromhex('8010020000'), expected)

    def sign(self, digest, expected=0x9000):
        assert len(digest) == 32
        return self.call(bytes.fromhex('8010010020') + digest + b'\x00', expected)


@contextmanager
def connect_rescue(emulator, root, env, name):
    # エミュレーターのCCIDクライアントをローカル試験用ソケットに接続する。
    with socket.socket() as listener:
        listener.setsockopt(socket.SOL_SOCKET, socket.SO_REUSEADDR, 1)
        listener.bind(('127.0.0.1', 35963))
        listener.listen(1)
        listener.settimeout(10)
        with process(['stdbuf','-oL','-eL',str(emulator)], root, env, name) as p:
            sock, address = listener.accept()
            with sock:
                assert address[0] == '127.0.0.1'
                for _ in range(100):
                    if p.poll() is not None:
                        raise RuntimeError((root/name).read_text(errors='replace'))
                    log = (root/name).read_text(errors='replace')
                    assert 'TPM path unavailable' not in log
                    if 'HID server listening on 127.0.0.1:' in log and 'SCAN' in log:
                        break
                    time.sleep(.05)
                else:
                    raise RuntimeError('rescue emulator not ready')
                dev = RescueConnection(sock)
                dev.select()
                yield dev
        assert 'TPM path unavailable' not in (root/name).read_text(errors='replace')


def verify(public, digest, signature):
    assert len(public) == 65 and len(signature) == 64
    key = ec.EllipticCurvePublicKey.from_encoded_point(ec.SECP256K1(), public)
    encoded = utils.encode_dss_signature(int.from_bytes(signature[:32], 'big'), int.from_bytes(signature[32:], 'big'))
    key.verify(encoded, digest, ec.ECDSA(utils.Prehashed(hashes.SHA256())))


def run(emulator, swtpm, preload):
    for port in (23211,23212,35962,35963):
        with socket.socket() as s:
            s.bind(('127.0.0.1', port))
    with tempfile.TemporaryDirectory(prefix='keycore-rescue-entropy-') as tmp:
        root = Path(tmp)
        (root/'tpm').mkdir()
        (root/'home').mkdir()
        peer = root/'peer.key'
        with peer.open('xb') as f:
            os.fchmod(f.fileno(), 0o600)
            f.write(ec.generate_private_key(ec.SECP256R1()).private_numbers().private_value.to_bytes(32, 'big'))
        sentinel = root/'fail-rng'
        env = dict(os.environ, HOME=str(root/'home'), PICO_NOVUS_TCTI='swtpm:host=127.0.0.1,port=23211', PICO_NOVUS_TPM_HANDLE='0x81010002', PICO_NOVUS_TPM_PIN='keycore-test-only', PICO_NOVUS_PEER_KEY_FILE=str(peer))
        env.pop('PICOKEYS_EMULATION_DISABLE_CCID', None)
        emulator_env = dict(env, LD_PRELOAD=str(preload), KEYCORE_TEST_RNG_FAULT=str(sentinel))
        args = [str(swtpm),'socket','--tpm2','--tpmstate','dir='+str(root/'tpm'),'--server','type=tcp,port=23211,bindaddr=127.0.0.1','--ctrl','type=tcp,port=23212,bindaddr=127.0.0.1','--flags','not-need-init,startup-clear']
        digest = hashlib.sha256(b'KeyCore rescue local test').digest()
        with process(args,root,env,'tpm.log') as tpm:
            time.sleep(.2)
            assert tpm.poll() is None
            with connect_rescue(emulator,root,emulator_env,'rescue-normal.log') as dev:
                public = dev.public_key()
                verify(public, digest, dev.sign(digest))
                print('rescue public key and signature PASS')
                sentinel.touch()
                try:
                    dev.sign(digest, 0x6400)
                finally:
                    sentinel.unlink()
                dev.public_key(0x6400)
                print('rescue signature rejects source fault and latches failure PASS')
            with connect_rescue(emulator,root,emulator_env,'rescue-restart.log') as dev:
                assert dev.public_key() == public
                verify(public, digest, dev.sign(digest))
                print('rescue restart preserves key and recovers PASS')
                sentinel.touch()
                try:
                    dev.public_key(0x6400)
                finally:
                    sentinel.unlink()
                dev.sign(digest, 0x6400)
                print('rescue public key rejects source fault and latches failure PASS')


if __name__ == '__main__':
    assert __debug__
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--emulator',type=Path,required=True)
    parser.add_argument('--swtpm',type=Path,required=True)
    parser.add_argument('--preload',type=Path,required=True)
    args = parser.parse_args()
    run(*(path.resolve(strict=True) for path in (args.emulator,args.swtpm,args.preload)))

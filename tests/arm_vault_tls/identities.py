"""QEMU専用の試験用認証局、相互TLSの両端と乱数入力を都度作り直す。"""
import datetime
import os
import struct
import sys

from cryptography import x509
from cryptography.hazmat.primitives import hashes, serialization
from cryptography.hazmat.primitives.asymmetric import ec
from cryptography.x509.oid import ExtendedKeyUsageOID, NameOID


def identities(extra=False):
    instant = datetime.datetime.now(datetime.timezone.utc).replace(microsecond=0)
    root = ec.generate_private_key(ec.SECP256R1())
    authority = x509.Name([x509.NameAttribute(NameOID.COMMON_NAME, 'Vault Fixture CA')])

    def issue(key, name, usage=None):
        ca = usage is None
        certificate = (x509.CertificateBuilder()
                       .subject_name(name).issuer_name(authority)
                       .serial_number(x509.random_serial_number()).public_key(key.public_key())
                       .not_valid_before(instant - datetime.timedelta(minutes=5))
                       .not_valid_after(instant + datetime.timedelta(hours=1))
                       .add_extension(x509.BasicConstraints(ca=ca, path_length=0 if ca else None), critical=True)
                       .add_extension(x509.KeyUsage(not ca, False, False, False, False, ca, ca, False, False), critical=True))
        if usage:
            certificate = certificate.add_extension(x509.ExtendedKeyUsage([usage]), critical=True)
        if usage == ExtendedKeyUsageOID.SERVER_AUTH:
            certificate = certificate.add_extension(x509.SubjectAlternativeName([x509.DNSName('keycore.test')]), critical=False)
        der = certificate.sign(root, hashes.SHA256()).public_bytes(serialization.Encoding.DER)
        if not 1 <= len(der) <= 768:
            raise ValueError('unexpected test certificate length')
        return struct.pack('<I', len(der)) + der.ljust(768, b'\0')

    data = struct.pack('<I', int(instant.timestamp())) + os.urandom(128) + issue(root, authority)
    purposes = [('keycore.test', ExtendedKeyUsageOID.SERVER_AUTH), ('test client', ExtendedKeyUsageOID.CLIENT_AUTH)]
    if extra:
        purposes.append(('unregistered', ExtendedKeyUsageOID.CLIENT_AUTH))
    for name, purpose in purposes:
        key = ec.generate_private_key(ec.SECP256R1())
        subject = x509.Name([x509.NameAttribute(NameOID.COMMON_NAME, name)])
        data += issue(key, subject, purpose) + key.private_numbers().private_value.to_bytes(32, 'big')
    return data


def create(path):
    with open(path, 'xb') as output:
        output.write(identities())


if __name__ == '__main__':
    create(sys.argv[1])

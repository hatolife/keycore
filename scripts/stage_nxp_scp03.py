#!/usr/bin/env python3
"""0122。固定したNXPのAESKeyセッションとT=1を評価用に隔離する。"""
import argparse
import hashlib
from pathlib import Path
from stage_nxp_t1 import REVISION, MANIFEST as T1

MANIFEST = Path(__file__).with_name('nxp-scp03.sha256')


def once(src, old, new):
	if src.count(old) != 1:
		raise ValueError('Unexpected NXP source layout')
	return src.replace(old, new)


def prepare(name, data):
	if name == 'fsl_sss_ftr.h':
		for off, on in [
			('SSS_HAVE_APPLET_SE050_E', 'SSS_HAVE_APPLET_SE05X_C'),
			('SSS_HAVE_SE05X_VER_07_02', 'SSS_HAVE_SE05X_VER_03_XX'),
			('SSS_HAVE_HOSTCRYPTO_NONE', 'SSS_HAVE_HOSTCRYPTO_USER'),
			('SSS_HAVE_SCP_NONE', 'SSS_HAVE_SCP_SCP03_SSS'),
			('SSS_HAVE_SE05X_AUTH_NONE', 'SSS_HAVE_SE05X_AUTH_AESKEY'),
			('SSSFTR_SE05X_AuthECKey', 'SSSFTR_SE05X_AuthSession'),
		]:
			for macro, value in [(off, 1), (on, 0)]:
				key = ('#define ' + macro + ' ').encode()
				data = once(data, key + str(value).encode(), key + str(1 - value).encode())
	if name.endswith('/fsl_sss_user_types.h'):
		# Miniに含まれないUser用AESの不透明ポインター。実体は保持せず固定Mbed TLSへ渡す。
		data = once(data, b'#include <../src/user/crypto/aes.h>', b'typedef struct kc_aes_ctx aes_ctx_t;')
	if name.endswith(('/nxScp03_Com.c', '/fsl_sss_se05x_scp03.c')):
		data = data.replace(b'\r\n', b'\n')
		data = once(data, b'memcmp(', b'mbedtls_ct_memcmp(')
		data = (b'#include <mbedtls/constant_time.h>\n#include <mbedtls/platform_util.h>\n'
			b'#if defined(INITIAL_HOST_CHALLANGE) || defined(FLOW_VERBOSE)\n#error No fixed challenge or tracing\n#endif\n' + data)
		if name.endswith('/fsl_sss_se05x_scp03.c'):
			end = b'exit:\n    return status;\n}\n\nsss_status_t nxScp03_Generate_SessionKey('
			clear = b''.join(b'    mbedtls_platform_zeroize(' + k + b', sizeof(' + k + b'));\n'
				for k in [b'sessionEncKey', b'sessionMacKey', b'sessionRmacKey'])
		else:
			end = b'exit:\n    return status;\n}\n\nstatic uint16_t nxpSCP03_RestoreSw_RAPDU('
			clear = b'    mbedtls_platform_zeroize(plaintextResponse, sizeof(plaintextResponse));\n'
		data = once(data, end, b'exit:\n' + clear + end[len(b'exit:\n'):])
	return data


def stage(source, out):
	files = {}
	for manifest in (T1, MANIFEST):
		for line in manifest.read_text().splitlines():
			expected, name = line.split('  ')
			path = source / name
			if path.is_symlink() or not path.resolve().is_relative_to(source.resolve()):
				raise ValueError('Unexpected NXP path: ' + name)
			value = path.read_bytes()
			if hashlib.sha256(value).hexdigest() != expected:
				raise ValueError('Unexpected NXP input: ' + name)
			files[name] = prepare(name, value)
	out.mkdir()
	for name, value in files.items():
		target = out / name
		target.parent.mkdir(parents=True, exist_ok=True)
		with target.open('xb') as f:
			f.write(value)
	print(f'PASS: NXP/plug-and-trust {REVISION} ({len(files)} pinned inputs, SCP03)')


if __name__ == '__main__':
	p = argparse.ArgumentParser(description=__doc__)
	p.add_argument('source', type=Path)
	p.add_argument('output', type=Path)
	args = p.parse_args()
	try:
		stage(args.source, args.output)
	except (OSError, ValueError) as error:
		p.error(str(error))

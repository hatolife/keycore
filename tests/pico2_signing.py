"""0093。0120と0126のELFだけを一時鍵で署名して照合する。鍵・更新画像は保存しない。"""
import argparse
import hashlib
import json
import os
from pathlib import Path
import re
import struct
import subprocess
import tempfile

from cryptography.hazmat.primitives import hashes, serialization
from cryptography.hazmat.primitives.asymmetric import ec, utils

ROOT = Path(__file__).resolve().parents[1]
TOOL = ROOT/'build/picotool-install/bin/picotool'


def require(ok, reason):
	if not ok:
		raise ValueError(reason)


def fingerprint(data):
	return hashlib.sha256(data).digest()


def test(directory, compilers, work):
	report = json.loads((directory/'report.json').read_text())
	mode = report['mode']
	source = directory/'pico_fido.elf'
	if report['board']=='rp2350ss_fg16' and mode=='integrated':
		mode = 'sss44-left'
	else:
		require(mode in ('minimal','integrated') and report['board']=='pico2','Unexpected firmware target')
	require(
		report['evaluation_only'] is True and report['secure_boot'] is False and
		fingerprint(source.read_bytes()).hex()==report['elf_sha256'], 'Expected verified RP2350 ELF')

	def run(*cmd):
		return subprocess.check_output(cmd,cwd=work,timeout=60,text=True)

	require(run(TOOL,'version','-s').strip()=='2.1.1', 'Unexpected picotool version')
	run('arm-none-eabi-objcopy','-O','binary',source,'unsigned.bin')
	original = (work/'unsigned.bin').read_bytes()
	table = 216 if mode=='sss44-left' else 180
	expected = ('a51c96166542cc38be091c1fc798f2d0c3d6946ffa2d8abe11424daa7bc3940c' if mode=='sss44-left'
		else '5720c2b8670c148b8a11b90224dad55aab485346125b2f58bb16703294af26b5')
	require(fingerprint(original[-table:-8]).hex()==expected,'Unexpected partition table')
	(work/'unsigned.sha').write_bytes(fingerprint(original))
	keys = {}
	for name in ('old','next','untrusted'):
		key = ec.generate_private_key(ec.SECP256K1())
		path = work/(name+'.pem')
		with path.open('xb') as stream:
			stream.write(key.private_bytes(serialization.Encoding.PEM,
				serialization.PrivateFormat.TraditionalOpenSSL,serialization.NoEncryption()))
		public = key.public_key()
		point = public.public_bytes(serialization.Encoding.X962,serialization.PublicFormat.UncompressedPoint)[1:]
		keys[name] = (path,public,point)
		(work/(name+'-key.sha')).write_bytes(fingerprint(point))

	def seal(label, signer, minor, clear=True):
		keyfile, public, point = keys[signer]
		image = label+'.bin'
		elf = label+'.elf'
		args = ['--clear'] if clear else []
		# OTP出力やrollback行の指定を行わない。固定版でSRAM消去を含む署名はELFから作る。
		run(TOOL,'seal','--sign','--hash',*args,source,elf,keyfile,'--major','9','--minor',str(minor))
		run('arm-none-eabi-objcopy','-O','binary',elf,image)
		for path in (elf,image):
			info = run(TOOL,'info','-a',path)
			for field in ('hash','signature'):
				require(re.findall(r'^ +'+field+r': +(.+)$',info,re.M)==['verified','verified'], 'picotool '+field)
			require(('Clear 0x20000000->0x20082000' in info)==clear, 'Wrong load map')
		data = (work/image).read_bytes()
		(work/(label+'.sha')).write_bytes(fingerprint(data))
		if clear:
			require(len(data)==len(original)+280 and data[:-288]==original[:-8] and
				data[-284:-280]==original[-4:] and data[-176:-112]==point, 'Unexpected image or public key')
			digest = fingerprint(struct.pack('<I',0x82000)+data[:-180])
			require(digest==data[-44:-12], 'Load map digest mismatch')
			signature = utils.encode_dss_signature(int.from_bytes(data[-112:-80],'big'),int.from_bytes(data[-80:-48],'big'))
			public.verify(signature,digest,ec.ECDSA(utils.Prehashed(hashes.SHA256())))

	for signer in keys:
		seal(signer,signer,17)
	seal('earlier','next',15)
	seal('no-clear','next',17,False)
	for path,_,_ in keys.values():
		path.unlink()
	require(not list(work.glob('*.json')) and not list(work.glob('*.pem')), 'Unexpected output')
	altered = bytearray((work/'next.bin').read_bytes())
	altered[0x1000] ^= 1
	(work/'altered.bin').write_bytes(altered)
	info = run(TOOL,'info','-a','altered.bin')
	require(re.search(r'^ +signature: +incorrect$',info,re.M) and re.search(r'^ +hash: +incorrect$',info,re.M),
		'Changed payload accepted')
	for compiler in compilers:
		print(compiler.name,run(compiler,mode).strip())


if __name__ == '__main__':
	parser = argparse.ArgumentParser(description=__doc__)
	parser.add_argument('verified',type=Path)
	parser.add_argument('executables',type=Path,nargs='+')
	args = parser.parse_args()
	os.umask(0o077)
	with tempfile.TemporaryDirectory() as directory:
		test(args.verified.resolve(),[p.resolve() for p in args.executables],Path(directory))

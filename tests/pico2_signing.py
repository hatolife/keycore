"""0093。0120・0126・0127のELFだけを一時鍵で署名して照合する。鍵・更新画像は保存しない。"""
import argparse
import hashlib
import json
import os
from pathlib import Path
import re
import struct
import subprocess
import tempfile
import sys

from cryptography.hazmat.primitives import hashes, serialization
from cryptography.hazmat.primitives.asymmetric import ec, utils
import rollback_fixture

ROOT = Path(__file__).resolve().parents[1]
TOOL = ROOT/'build/picotool-install/bin/picotool'
sys.path.insert(0,str(ROOT/'scripts'))
import check_pico2 as inspector

TARGETS = {'minimal': (0x50494332, 1), 'integrated': (0x50494332, 2),
	'sss44-left': (0x46473136, 3), 'sss44-ram': (0x46473136, 4)}


def require(ok, reason):
	if not ok:
		raise ValueError(reason)


def fingerprint(data):
	return hashlib.sha256(data).digest()


def manifests(work, mode):
	"""配布目録用の鍵はROM署名用と分離し、秘密鍵をファイルに保存しない。"""
	board, role = TARGETS[mode]
	issuer = ec.generate_private_key(ec.SECP256R1())
	alternate = ec.generate_private_key(ec.SECP256R1())
	for label, authority in [('issuer', issuer), ('replacement', alternate)]:
		point = authority.public_key().public_bytes(serialization.Encoding.X962, serialization.PublicFormat.UncompressedPoint)
		(work / (label + '.point')).write_bytes(point[1:])

	def make(name, image='next', key='next', authority=issuer, generation=4, serial=38, change=None, purpose=role):
		data = (work / (image + '.bin')).read_bytes()
		header = b'KeyCore RP2350\x00\x01' + struct.pack('<6I', board, purpose, 0x90011, len(data), generation, serial)
		body = bytearray(header + (work / 'unsigned.sha').read_bytes() +
			(work / (key + '-key.sha')).read_bytes() + fingerprint(data))
		require(len(body) == 136, 'Manifest layout')
		if change is not None:
			body[change] ^= 1
		signature = authority.sign(bytes(body), ec.ECDSA(hashes.SHA256()))
		authority.public_key().verify(signature, bytes(body), ec.ECDSA(hashes.SHA256()))
		r, s = utils.decode_dss_signature(signature)
		(work / (name + '.kcrm')).write_bytes(body + r.to_bytes(32, 'big') + s.to_bytes(32, 'big'))
		return fingerprint(body)

	(work / 'statement.sha').write_bytes(make('approved'))
	# 正しい鍵・本体・ハッシュを使用し、同じ基板の別用途で署名した目録も生成する。
	make('other-role',purpose={1:2,2:1,3:4,4:3}[role])
	make('later', serial=39)
	make('previous', image='old', key='old')
	make('other-authority', authority=alternate)
	make('rotated', authority=alternate, generation=5, serial=39)
	make('stale', serial=37)
	make('unset', serial=0)
	make('foreign-firmware', image='untrusted', key='untrusted')
	make('no-clear', image='no-clear')
	# 目録の署名自体は有効。項目別の検査を省略していないことを確認する。
	for i in [0, 15, 16, 20, 21, 24, 28, 32, 40, 72, 104]:
		make('changed-' + str(i), change=i)


def test(directory, compilers, work, arm):
	report = json.loads((directory/'report.json').read_text())
	mode = report['mode']
	source = directory/'pico_fido.elf'
	fg16 = report['board']==inspector.FG16
	if fg16:
		require(mode in ('integrated','sss44-ram'),'Unexpected FG16 mode')
		if mode=='integrated':
			mode='sss44-left'
	else:
		require(mode in ('minimal','integrated') and report['board']=='pico2','Unexpected firmware target')
	require(
		report['evaluation_only'] is True and report['secure_boot'] is False and
		fingerprint(source.read_bytes()).hex()==report['elf_sha256'], 'Expected verified RP2350 ELF')

	def run(*cmd):
		return subprocess.check_output(cmd,cwd=work,timeout=240,text=True)

	require(run(TOOL,'version','-s').strip()=='2.1.1', 'Unexpected picotool version')
	# report.jsonの機種と用途を書き換えても別版として署名できないよう、ELF自体を検査する。
	profile='integrated' if fg16 else mode
	inspector.verify_info(run(TOOL,'info','-a',source),report['board'],mode=profile,ram=mode=='sss44-ram')
	inspector.verify_symbols(run('arm-none-eabi-nm','-n',source).splitlines(),profile,report['board'],ram=mode=='sss44-ram')
	run('arm-none-eabi-objcopy','-O','binary',source,'unsigned.bin')
	original = (work/'unsigned.bin').read_bytes()
	table = 216 if fg16 else 180
	expected = ('a51c96166542cc38be091c1fc798f2d0c3d6946ffa2d8abe11424daa7bc3940c' if fg16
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
	manifests(work, mode)
	templates = subprocess.check_output([compilers[0].parent/'metadata'], cwd=work, timeout=10)
	rollback_fixture.generate(work, TARGETS[mode], original[-table-20:], templates)
	if arm:
		subprocess.run(['sh',ROOT/'tests/arm_update/run.sh',directory.parent,mode],cwd=work,timeout=180,check=True)
	for compiler in compilers:
		print(compiler.name,run(compiler,mode).strip())
		print(compiler.name,run(str(compiler)+'-rollback',str(TARGETS[mode][1])).strip())


if __name__ == '__main__':
	parser = argparse.ArgumentParser(description=__doc__)
	parser.add_argument('--run-arm',action='store_true')
	parser.add_argument('verified',type=Path)
	parser.add_argument('executables',type=Path,nargs='+')
	args = parser.parse_args()
	os.umask(0o077)
	with tempfile.TemporaryDirectory() as directory:
		test(args.verified.resolve(),[p.resolve() for p in args.executables],Path(directory),args.run_arm)

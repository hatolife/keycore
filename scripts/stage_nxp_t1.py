#!/usr/bin/env python3
"""0122。NXP Plug & Trust Mini v04.08.02のT=1だけを隔離する。"""
import argparse
import hashlib
from pathlib import Path

REVISION = '7102413e0457d3dfa4fc4be686ca8ec50bd9f5e2'
MANIFEST = Path(__file__).with_name('nxp-t1.sha256')


def stage(source,out):
	data = {}
	for line in MANIFEST.read_text().splitlines():
		expected,name = line.split('  ')
		path = source/name
		value = path.read_bytes()
		if name in data or path.is_symlink() or hashlib.sha256(value).hexdigest()!=expected:
			raise ValueError('Unexpected NXP input: '+name)
		data[name] = value
	# 上流の既定値はSE050E、07_02。評価するCと03_XXに限定する。
	config = data['fsl_sss_ftr.h']
	for name,old in [('APPLET_SE050_E',1),('APPLET_SE05X_C',0),('SE05X_VER_07_02',1),('SE05X_VER_03_XX',0)]:
		key = ('#define SSS_HAVE_'+name+' ').encode()
		before = key+str(old).encode()
		if config.count(before)!=1:
			raise ValueError('Unexpected NXP configuration')
		config = config.replace(before,key+str(1-old).encode())
	data['fsl_sss_ftr.h'] = config
	out.mkdir()
	for name,value in data.items():
		path = out/name
		path.parent.mkdir(parents=True,exist_ok=True)
		with path.open('xb') as f:
			f.write(value)
	print(f'PASS: NXP/plug-and-trust {REVISION} ({len(data)} pinned inputs)')


if __name__=='__main__':
	p = argparse.ArgumentParser(description=__doc__)
	p.add_argument('source',type=Path)
	p.add_argument('output',type=Path)
	args = p.parse_args()
	try:
		stage(args.source,args.output)
	except (OSError,ValueError,KeyError) as error:
		p.error(str(error))

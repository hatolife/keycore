#!/usr/bin/env python3
"""0115〜0117。別外形の短縮候補を再生成し、元の製造セットとは分けて検査する。"""
import argparse
from hashlib import sha256
import os
from pathlib import Path
import runpy
import shutil
import subprocess
import sys
from tempfile import TemporaryDirectory

import pcbnew as k

from check_fg16_cut import CUT, copper, connectivity, exposure
from check_rp2350ss_fg16 import (CARRIER, CARRIER_NETS, MODULE, ROOT, audit, check_interface,
	netlist, require, rows, run)
from fg16_probes import rear
from fg16_short import NAME, PADS, REMOVED, generate, point, xy

SHORT_NETS = 'fcca1796429d82ed9aadda807c2aacae57598cfa01611d196e6ce83e8049011d'
CONTACTS = {'SWCLK':{'U1.24','TP1.1'},'SWDIO':{'U1.25','TP2.1'},'RUN':{'U1.26','TP7.1'},
	'USB_BOOT':{'R7.2','TP8.1'},'QSPI_SS':{'U1.60','U2.1','R7.1','R11.2'}}


def inspect(board,parts,nets,*,regulator=False,usb=False):
	# 同じネット名のまま島が分かれた場合も検出する。
	geometry,centres = copper(board)
	pins,opens = connectivity(geometry,centres,CUT)
	require(not opens and pins==nets,'Continuity or terminal mismatch '+str(opens))
	require(not exposure(geometry,CUT) and not exposure(geometry,CUT-300000),'Tail copper')
	require(not REMOVED.intersection(parts) and 'TP5' not in parts,'Full-length hardware in short edition')
	require(parts['R7']=='1k' and parts['R11']=='10k','BOOTSEL resistance')
	for net,expected in CONTACTS.items():
		require(pins[net]==expected,'Probe net '+net)
	require(board.GetCopperLayerCount()==4,'Stackup')
	# 外形描画線の太さを含むバウンディングボックスではなく、外形の中心線を測る。
	edges = [d for d in board.GetDrawings() if d.GetLayer()==k.Edge_Cuts]
	x,y = zip(*(xy(p) for d in edges for p in (d.GetStart(),d.GetEnd())))
	require(len(edges)==10 and (min(x),max(x),min(y),max(y))==(49.4,65.4,50.,83.13),'Outline size')
	fps = {f.GetReference():f for f in board.GetFootprints()}
	for ref,position in PADS.items():
		pad = fps[ref].FindPadByNumber('1')
		require(pad.GetPosition()==point(*position) and pad.GetSize(k.B_Cu)==point(1,1) and
			set(pad.GetLayerSet().Seq())=={k.B_Cu,k.B_Mask},'Back pad '+ref)
	for row in rows(CARRIER/'interface.csv'):
		pad = fps[row['Module header']].FindPadByNumber(row['Module pin'])
		pos = point(57.4+float(row['X mm']),50+float(row['Y mm from USB edge']))
		require(pad.GetPosition()==pos and pad.GetNetname()==row['Module net'],'Header '+row['Carrier pad'])
	traces = set()
	vias = set()
	for track in board.GetTracks():
		a,b = sorted((xy(track.GetStart()),xy(track.GetEnd())))
		if isinstance(track,k.PCB_VIA):
			require(a not in vias and track.GetDrillValue()==200000,'Via drill')
			vias.add(a)
			continue
		t = track.GetLayer(),a,b
		dx,dy = abs(a[0]-b[0]),abs(a[1]-b[1])
		require(a!=b and t not in traces and (not dx*dy or abs(dx-dy)<.000002),'Repeated or angled trace '+str(t))
		traces.add(t)
	require((len(vias),len(traces))==((112,684) if usb else (112,679) if regulator else (111,663)),'Check route changes')
	print(f'FG16 16 x 33.13 mm, 74 nets, 236 pads, {len(traces)} traces, {len(vias)} vias, 4 rear pads')


def check(work,python,regulator,usb):
	path = generate(work,regulator=regulator,usb=usb)
	parts,nets = audit(work,path.stem,SHORT_NETS,(54,74,236))
	diagnostic = () if usb else ('--known-j1-conflict',)
	run(work,sys.executable,ROOT/'scripts/check_fg16_pins.py',path,'--short',*diagnostic)
	if usb:
		from fg16_j1_chart import chart
		svg = chart()
		require((ROOT/'docs/fg16-j1.svg').read_text()==svg,'J1 guide differs')
		(work/'j1.svg').write_text(svg)
	board = k.LoadBoard(str(path))
	inspect(board,parts,nets,regulator=regulator,usb=usb)
	if regulator:
		from check_fg16_power import compare
		compare(work,board,usb=usb)
	probes = rear(board)
	require((ROOT/'docs/fg16-short-probes.svg').read_text()==probes,'Rear probe view differs')
	(work/'probes.svg').write_text(probes)
	# 読込みだけでもKiCadがプロジェクトの隣にローカル設定を作るため、キャリアも複製する。
	for ext in ('kicad_pcb','kicad_sch','kicad_pro'):
		shutil.copyfile(CARRIER/('sss44.'+ext),work/('sss44.'+ext))
	run(work,'kicad-cli','sch','export','netlist','--format','kicadxml','-o','carrier.xml','sss44.kicad_sch')
	_,carrier = netlist(work/'carrier.xml',CARRIER_NETS,(50,51,126))
	check_interface(nets,carrier,rows(CARRIER/'interface.csv'),short=True)
	run(work,sys.executable,CARRIER/'verify_pair.py','--carrier',work/'sss44.kicad_pcb','--module',path,'--svg',work/'pair.svg')
	# 未調整のペーストはD2を含む。試験以外に持ち出さない。
	run(work,'kicad-cli','pcb','export','gerbers','--subtract-soldermask','--layers',
		'F.Cu,In1.Cu,In2.Cu,B.Cu,F.Mask,B.Mask,F.Paste,Edge.Cuts','-o','gerbers/',path)
	run(work,'kicad-cli','pcb','export','drill','--excellon-separate-th','-o','gerbers/',path)
	mode = '--usb' if usb else '--regulator' if regulator else '--short'
	run(work,python,ROOT/'tests/fg16_cam_cut.py',mode,work/'gerbers')
	render = runpy.run_path(str(MODULE.parent/'render-direct-labels.py'))['render']
	label = '33.13 mm • '+('USB • ' if usb else 'REG • ' if regulator else '')+'EVALUATION ONLY'
	render(path,work/'layers.svg',label,False,detailed=True)
	for file in (path,path.with_suffix('.kicad_sch')):
		print(sha256(file.read_bytes()).hexdigest(),file.name)


def main():
	parser = argparse.ArgumentParser(description=__doc__)
	variant = parser.add_mutually_exclusive_group()
	variant.add_argument('--usb',action='store_true',help='use revised regulator and check J1 against the FG drawing')
	variant.add_argument('--regulator',action='store_true',help='move C5 and revise the regulator and USB routing')
	parser.add_argument('--out',type=Path,help='save the checked KiCad and SVG review in a new directory')
	parser.add_argument('--cam-python',default=sys.executable,help='Python with Pillow, NumPy and SciPy')
	args = parser.parse_args()
	require(not sys.flags.optimize and not os.environ.get('PYTHONOPTIMIZE'),'Enable Python assertions')
	version = subprocess.check_output(['kicad-cli','version'],text=True).strip()
	require(version.startswith('10.0.') and k.GetBuildVersion().startswith(version),'KiCad 10.0.x CLI and Python')
	python = shutil.which(args.cam_python)
	require(python and not (args.out and args.out.exists()),'Check --cam-python and choose a new --out')
	with TemporaryDirectory() as tmp:
		work = Path(tmp)
		check(work,os.path.abspath(python),args.regulator or args.usb,args.usb)
		if args.out:
			args.out.mkdir(parents=True)
			for p in work.iterdir():
				if p.stem=='sss44':
					continue
				if p.suffix=='.pretty':
					shutil.copytree(p,args.out/p.name)
				elif p.name.endswith('-lib-table') or p.suffix in ('.kicad_sch','.kicad_sym','.kicad_pcb',
						'.kicad_pro','.kicad_dru','.svg','.json','.xml','.csv'):
					shutil.copyfile(p,args.out/p.name)
	print('FG drawing evaluation only. Check the physical lot. Do not fabricate.' if args.usb else
		'Design checks complete. STOP: J1 conflict. Do not fabricate or cut the 40.78 mm board.')


if __name__=='__main__':
	main()

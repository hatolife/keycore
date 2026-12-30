#!/usr/bin/env python3
"""0115〜0117。現行FG16単品とSSS44の接続・製造データを原本のコピーで検証する。"""
import csv
from decimal import Decimal
import hashlib
import json
import os
from pathlib import Path
import shutil
import subprocess
import sys
import tempfile
import xml.etree.ElementTree as ET
from zipfile import ZipFile

ROOT = Path(__file__).resolve().parents[1]
MODULE = ROOT/'hardware/rp2350ss/16mm'
CARRIER = ROOT/'hardware/sss44'
CAM = MODULE/'manufacturing/single-cam'
BASE = 'rp2350ss-fg-16mm-slim3-fit'
NOTES = 'rp2350ss-fg16-annotated'
MODULE_NETS = 'b6070fa0088ea58c63a8dc48e47de0c173a8b5266cc9d6203ff994c46e7150ac'
CARRIER_NETS = '7d34cdeb65cb17f7e2b6d8b44fb8ee88dd3ca5be15df830e0ddb9e276e9072e9'
LAYERS = 'F.Cu,In1.Cu,In2.Cu,B.Cu,F.Paste,F.Silkscreen,B.Silkscreen,F.Mask,B.Mask,Edge.Cuts'


def require(ok, reason):
	if not ok:
		raise ValueError(reason)


def run(folder, *args):
	subprocess.run(args, cwd=folder, check=True,timeout=180)


def rows(path):
	with path.open(encoding='utf-8-sig', newline='') as f:
		return list(csv.DictReader(f))


def audit(folder, base, digest, counts, *, pcb=True):
	sch = base+'.kicad_sch'
	common = ['--format','json','--exit-code-violations','--severity-all']
	run(folder,'kicad-cli','sch','erc',*common,'-o','erc.json',sch)
	erc = json.loads((folder/'erc.json').read_text())
	require(erc['sheets'] and not any(s['violations'] for s in erc['sheets']), 'ERC '+base)
	if pcb:
		run(folder,'kicad-cli','pcb','drc',*common,'--refill-zones','--all-track-errors',
			'--schematic-parity','-o','drc.json',base+'.kicad_pcb')
		drc = json.loads((folder/'drc.json').read_text())
		require(not (drc['violations'] or drc['unconnected_items'] or drc['schematic_parity']), 'DRC '+base)
		print(base,'ignored ERC/DRC rules:',len(erc['ignored_checks']),len(drc['ignored_checks']))
	run(folder,'kicad-cli','sch','export','netlist','--format','kicadxml','-o','nets.xml',sch)
	return netlist(folder/'nets.xml',digest,counts)


def netlist(path, expected, counts):
	xml = ET.parse(path)
	parts = {c.get('ref'):c.findtext('value') for c in xml.findall('.//comp')}
	nets = {}
	lines = []
	for net in xml.findall('.//net'):
		name = net.get('name')
		require(name and name not in nets, 'Duplicate net')
		nets[name] = set()
		for node in net.findall('node'):
			ref, pin = node.get('ref'), node.get('pin')
			nets[name].add(ref+'.'+pin)
			lines.append((name,ref,pin))
	require((len(parts),len(nets),len(lines))==counts, 'Unexpected components, nets or pins')
	canonical = '\n'.join('\t'.join(line) for line in sorted(lines)).encode()
	require(hashlib.sha256(canonical).hexdigest()==expected, 'Net or pin changed since FG16 review')
	return parts,nets


def check_interface(module,carrier,table,*,short=False):
	# 回路図のcol_1〜6 / row_1〜4は、端子表・ファームウェアでは0始まり。
	pins = {'SPLIT_DATA':10,**{'ROW'+str(i):v for i,v in enumerate((23,22,18,15))},
		**{'COL'+str(i):v for i,v in enumerate((24,4,3,2,29,0))}}
	usage = {'SPLIT_DATA':'data','GND':'GND','5V_SYS: single-source prototype only':'VCC'}
	for prefix,count in [('COL',6),('ROW',4)]:
		usage.update({prefix+str(i):prefix.lower()+'_'+str(i+1) for i in range(count)})
	seen = set()
	for row in table:
		pad = row['Carrier pad']
		header = row['Module header']
		n = int(row['Module pin'])
		net = row['Module net']
		use = row['SSS44 reference use']
		expected = {'J2':'L','J3':'R'}[header]+f'{n:02d}'
		require(pad==expected and 1<=n<=13 and pad not in seen, 'Invalid retained pad '+pad)
		seen.add(pad)
		require(header+'.'+str(n) in module[net], 'FG16 net '+pad)
		matches = [name for name,nodes in carrier.items() if 'U1.'+pad in nodes]
		require(len(matches)==1, 'Ambiguous carrier pad '+pad)
		if use=='Reserved / NC':
			require(matches[0].startswith('unconnected-') and len(carrier[matches[0]])==1, 'Unexpected use '+pad)
		else:
			require(matches[0]==usage.pop(use), 'Carrier net '+pad)
			require(net==('GP'+str(pins[use]) if use in pins else use.split(':')[0]), 'GPIO drift '+pad)
	require(len(seen)==26 and not usage, 'Missing pad or role')
	for i in range(1,23):
		require('SW%d.1'%i in carrier['col_%d'%((i-1)%6+1)] and
			'D%d.1'%i in carrier['row_%d'%((i-1)//6+1)] and
			carrier['Net-(D%d-A)'%i]=={'D%d.2'%i,'SW%d.2'%i}, 'Matrix change at SW%d'%i)
	for name,nodes in {'SE_ENA':'R17.2 U1.27 U3.11','SE_SDA':'R12.2 U1.32 U3.9',
			'SE_SCL':'R13.2 U1.33 U3.10','SE_VCC':'U3.15 U3.18' if short else 'C20.1 C21.1 U3.15 U3.18',
			'VBUS_SENSE':'C26.1 R10.1 R9.2 U1.37'}.items():
		require(module[name]==set(nodes.split()), 'Dedicated net '+name)
	require({'U3.12','C19.1','R12.1','R13.1','R17.1'}<=module['3V3'] and
		{'U3.14','U3.1','U3.17','U3.19','U3.21','C19.2'}<=module['GND'], 'U3 supply or reset')


def check_parts(parts,positions,bom,cpl,led):
	ordered = {}
	for row in bom:
		for ref in row['Designator'].split(','):
			require(ref not in ordered, 'Duplicate BOM entry '+ref)
			ordered[ref] = row['LCSC Part #']
	expected = set(positions)-{'C20','C21'}-(set() if led else {'D2'})
	require(set(ordered)==expected=={r['Designator'] for r in cpl} and len(cpl)==len(expected)==50+led,
		'Placement, BOM or DNP mismatch')
	for ref,value,part in [('J1','FG-C51911911','C51911911'),('R1','5.1k','C25905'),
			('R2','5.1k','C25905'),('R3','27R','C100353'),('R4','27R','C100353'),('U1','RP2350A-A4','C9900206085'),('U2','W25Q128JVPIQ','C190862'),
			('U3','SE050C1HQ1/Z01SCZ','C2650415'),('R12','3.3k','C25890'),('R13','3.3k','C25890'),
			('R17','10k','C25744'),('C19','100n','C1525'),('C2','10u / 6.3V','C19702'),('C25','100n / 10V','C1525')]:
		require(parts.get(ref)==positions.get(ref,{}).get('Val')==value and ordered.get(ref)==part,
			'Review part '+ref)
	if led:
		require(ordered.get('D2')=='C52917434','D2 part')
	for row in cpl:
		ref = row['Designator']
		actual = positions[ref]
		# J1のCPLだけは基板端の機械原点から筐体中心へ3.25 mm補正する。
		x = Decimal(actual['PosX'])
		y = Decimal(actual['PosY'])-(Decimal('3.25') if ref=='J1' else 0)
		require(actual['Side']=='top' and row['Layer']=='Top' and Decimal(row['Mid X'])==x and
			Decimal(row['Mid Y'])==y and (Decimal(row['Rotation'])-Decimal(actual['Rot']))%360==0,
			'CPL coordinate, side or angle '+ref)


def manufacturing(folder,parts):
	pcb = BASE+'.kicad_pcb'
	run(folder,'kicad-cli','pcb','export','pos','--format','csv','--units','mm','--side','front','-o','pos.csv',pcb)
	placed = rows(folder/'pos.csv')
	positions = {r['Ref']:r for r in placed}
	require(len(placed)==len(positions)==53, 'Unexpected placement count')
	run(folder,'kicad-cli','pcb','export','gerbers','--subtract-soldermask','--layers',LAYERS,'-o','gerbers/',pcb)
	run(folder,'kicad-cli','pcb','export','drill','--excellon-separate-th','-o','gerbers/',pcb)
	source = CAM/'source-20870f1.zip'
	def normalize(data):
		# 版・日時のメタデータだけを除外する。座標・命令・ネット属性は同一であること。
		headers = (b'%TF.GenerationSoftware,',b'%TF.CreationDate,',b'G04 Created by KiCad (PCBNEW ',
			b'; DRILL file KiCad ',b'; #@! TF.CreationDate,',b'; #@! TF.GenerationSoftware,')
		return [line for line in data.splitlines() if not line.startswith(headers)]
	with ZipFile(source) as archive:
		names = [s for s in archive.namelist() if s.startswith('gerbers/') and not s.endswith(('/','.gbrjob'))]
		require(len(set(names))==len(names)==12, 'Unexpected CAM layers')
		for name in names:
			require(name=='gerbers/'+Path(name).name and normalize(archive.read(name))==
				normalize((folder/name).read_bytes()), 'CAM source differs from PCB '+name)
	for led in (False,True):
		target = CAM/'led-fitted' if led else CAM
		output = folder/('led' if led else 'standard')
		check_parts(parts,positions,rows(target/'BOM.csv'),rows(target/'CPL.csv'),led)
		run(folder,sys.executable,'-I',CAM/'single.py',source,output,*(['--fit-d2'] if led else []))
		files = list(output.iterdir())
		require(len(files)==5, 'Missing generated file')
		for path in files:
			require(path.read_bytes()==(target/path.name).read_bytes(), 'Frozen CAM mismatch '+path.name)


def main():
	require(not sys.flags.optimize and not os.environ.get('PYTHONOPTIMIZE'),'Use Python with assertions')
	version = subprocess.check_output(['kicad-cli','version'],text=True).strip()
	require(version.startswith('10.0.'),'KiCad 10.0 required')
	with tempfile.TemporaryDirectory() as tmp:
		work = Path(tmp)
		for src,dst in [(MODULE,work),(MODULE/'annotated',work/'annotated'),(CARRIER,work/'carrier')]:
			dst.mkdir(exist_ok=True)
			for p in src.iterdir():
				if p.name.endswith('-lib-table') or p.suffix in ('.kicad_sch','.kicad_pcb','.kicad_pro','.kicad_dru','.kicad_sym'):
					shutil.copyfile(p,dst/p.name)
				elif p.suffix=='.pretty':
					shutil.copytree(p,dst/p.name)
		for ext,sha in [('pcb','cc1d020dc38e8fe63ad50d8f2481d7c63b3cdcc6a5d4ada1e90bd95be22b48de'),
				('pro','39f50d937258146aab869344acb44c93fd0e9737bd4e2f2ad5cc60a829ad2779'),
				('dru','d4ed50b6e865fb77649ecdd5bd2663cc07d4f70f48c9cec2799583030cb34956')]:
			require(hashlib.sha256((work/(BASE+'.kicad_'+ext)).read_bytes()).hexdigest()==sha, 'Review FG16 '+ext)
		module = audit(work,BASE,MODULE_NETS,(61,75,254))
		copy = audit(work/'annotated',NOTES,MODULE_NETS,(61,75,254),pcb=False)
		require(module==copy,'Annotated schematic differs')
		carrier = audit(work/'carrier','sss44',CARRIER_NETS,(50,51,126))
		check_interface(module[1],carrier[1],rows(CARRIER/'interface.csv'))
		manufacturing(work,module[0])
		run(work,sys.executable,CARRIER/'verify_pair.py','--carrier',work/'carrier/sss44.kicad_pcb',
			'--module',work/(BASE+'.kicad_pcb'))
		print('KiCad',version,'full-length FG16 / SSS44, interface, CAM source and both BOM/CPL sets agree')
		run(work,sys.executable,ROOT/'scripts/check_fg16_pins.py',BASE+'.kicad_pcb',
			'--annotated','annotated/nets.xml','--known-j1-conflict')
		run(work,sys.executable,ROOT/'scripts/check_fg16_cut.py')


if __name__=='__main__':
	main()

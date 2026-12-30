#!/usr/bin/env python3
"""0115・0117。FG16の論理端子とメーカー図から読んだ部品面のランド順を照合する。"""
import argparse
from collections import defaultdict
from pathlib import Path
import xml.etree.ElementTree as ET

import pcbnew as k

from check_rp2350ss_fg16 import require

# 図面の出典、別名と基板上の視点はdocs/fg16-pins.mdとdocs/fg16-j1.mdを参照。
# 端子1から順に (名前, 割当先)。開放は個別のNCネットを要求する。
PARTS = {
	'U1':('RP2350A-A4','RP2350A'),
	'U2':('W25Q128JVPIQ','W25Q128JVPIQ'),
	'U3':('SE050C1HQ1/Z01SCZ','SE050C1'),
	'U4':('AP2112K-3.3','AP2112K-3.3'),
	'U5':('USBLC6-2SC6','USBLC6-2SC6'),
	'D1':('PMEG2010ER','PMEG2010ER'),
	'D2':('WS2812B-2020-V6','WS2812B-2020-V6'),
	'X1':('ABM8-272-T3 / 12MHz','ABM8'),
	'L1':('3.3uH','AOTA-B201610S3R3-101-T'),
	'J1':('FG-C51911911','FG-C51911911'),
}
CONTACTS = {
	'A1B12':('GND','GND'),'A4B9':('VBUS','USB_VBUS'),'A5':('CC1','CC1'),
	'A6':('D+','USB_D_P'),'A7':('D-','USB_D_N'),'A8':('SBU1','NC'),
	'A9B4':('VBUS','USB_VBUS'),'A12B1':('GND','GND'),'B5':('CC2','CC2'),
	'B6':('D+','USB_D_P'),'B7':('D-','USB_D_N'),'B8':('SBU2','NC'),
	**{s:(s,'GND') for s in ('SH1','SH2','SH3','SH4')}}
# FGの推奨図は開口が下。基板を部品面から見て開口が上になるよう180度回す。
DRAWING = tuple(reversed('A1B12 A4B9 B8 A5 B7 A6 A7 B6 A8 B5 A9B4 A12B1'.split()))
ORIGINAL = tuple('A1B12 A4B9 A5 B8 A6 B7 A7 B6 A8 B5 A9B4 A12B1'.split())
XS = (-3.2,-2.4,-1.75,-1.25,-.75,-.25,.25,.75,1.25,1.75,2.4,3.2)
PATHS = {'CC1':'J1.A5 R1.1','CC2':'J1.B5 R2.1',
	'USB_D_P':'J1.A6 J1.B6 U5.6','USB_D_N':'J1.A7 J1.B7 U5.4',
	'ESD_P':'U5.1 R3.1','ESD_N':'U5.3 R4.1','USB_DP':'R3.2 U1.52','USB_DM':'R4.2 U1.51',
	'USB_VBUS':'C3.1 D1.2 J1.A4B9 J1.A9B4 R9.1 U5.5'}


def pins(short):
	def numbered(names,nets):
		a,b = names.split(),nets.split()
		require(len(a)==len(b),'Pin table length')
		return {str(i+1):(n if n!='-' else '',b[i]) for i,n in enumerate(a)}
	# RP2350A QFN-60。GPIOの連番と電源、アナログ、QSPIの位置を別に定義する。
	gpio = dict(zip([2,3,4,5,7,8,9,10,12,13,14,15,16,17,18,19,27,28,29,
		31,32,33,34,35,36,37,40,41,42,43],range(30)))
	uses = {16:'SE_ENA',17:'LED_CTL',20:'SE_SDA',21:'SE_SCL',25:'VBUS_SENSE'}
	u1 = {str(i):('GPIO'+str(n),'NC' if short and 11<=n<=14 else uses.get(n,'GP'+str(n)))
		for i,n in gpio.items()}
	for n in (1,11,20,30,38,45):
		u1[str(n)] = 'IOVDD','3V3'
	for n in (6,23,39):
		u1[str(n)] = 'DVDD','1V1'
	for n,name in enumerate('XIN XOUT'.split(),21):
		u1[str(n)] = name,name
	for n,name in enumerate('SWCLK SWDIO RUN'.split(),24):
		u1[str(n)] = name,name
	for n,name in enumerate('VREG_AVDD VREG_PGND VREG_LX VREG_VIN VREG_FB USB_DM USB_DP USB_OTP_VDD QSPI_IOVDD QSPI_SD3 QSPI_SCLK QSPI_SD0 QSPI_SD2 QSPI_SD1 QSPI_SS GND_EP'.split(),46):
		u1[str(n)] = name,{47:'GND',49:'3V3',50:'1V1',53:'3V3',54:'3V3',61:'GND'}.get(n,name)
	u1['44'] = 'ADC_AVDD','3V3'
	return {
		'U1':u1,
		'U2':numbered('CS# IO1 IO2 GND IO0 CLK IO3 VCC EP',
			'QSPI_SS QSPI_SD1 QSPI_SD2 GND QSPI_SD0 QSPI_SCLK QSPI_SD3 3V3 GND'),
		'U3':numbered('LB NC IO1 NC NC NC NC NC SDA SCL ENA VIN CLK RST_N VOUT IO2 LA VCC VSS NC EP',
			'GND NC NC NC NC NC NC NC SE_SDA SE_SCL SE_ENA 3V3 NC GND SE_VCC NC GND SE_VCC GND NC GND'),
		'U4':numbered('IN GND EN NC OUT','5V_SYS GND 5V_SYS NC 3V3'),
		'U5':numbered('IO1 GND IO2 IO2 VBUS IO1','ESD_P GND ESD_N USB_D_N USB_VBUS USB_D_P'),
		'D1':numbered('- -','5V_SYS USB_VBUS'),
		'D2':numbered('DOUT GND DIN VDD','NC GND LED_DIN 3V3'),
		'X1':numbered('X1 CASE X2 CASE','XIN GND XTAL_OUT GND'),
		'L1':numbered('- -','1V1 VREG_LX'),
		'J1':CONTACTS}


def check_nets(nets,values):
	for name,group in PATHS.items():
		require(nets[name]==set(group.split()),'USB path '+name)
	for i in range(1,5):
		ref = 'R'+str(i)
		require(values[ref]==('5.1k' if i<=2 else '27R'),'Resistance '+ref)
	require({'R1.2','R2.2'}<=nets['GND'],'Missing CC pull-down')


def footprint(r,drawing):
	return 'FG-C51911911-DWG' if drawing and r=='J1' else PARTS[r][1]


def schematic(xml,expected,*,drawing=False):
	nodes = {}
	nets = defaultdict(set)
	for net in xml.findall('./nets/net'):
		name = net.get('name')
		require(name and name not in nets,'Duplicate net '+str(name))
		for node in net.findall('node'):
			key = node.get('ref')+'.'+node.get('pin')
			require(key not in nodes,'Duplicate '+key)
			nodes[key] = name,node
			nets[name].add(key)
	values = {}
	checked = {}
	for c in xml.findall('./components/comp'):
		r = c.get('ref')
		require(r not in values,'Duplicate component '+r)
		values[r] = c.findtext('value')
		if r not in expected:
			continue
		lib = c.find('libsource')
		group,part = lib.get('lib'),lib.get('part')
		require(values[r]==PARTS[r][0] and c.findtext('footprint')==('FG16:' if r=='J1' else 'Astra:')+footprint(r,drawing),
			'Part or package '+r)
		symbols = xml.findall(f'./libparts/libpart[@lib="{group}"][@part="{part}"]')
		require(len(symbols)==1,'Symbol '+r)
		raw = symbols[0].findall('./pins/pin')
		names = {p.get('num'):p.get('name') for p in raw}
		require(len(raw)==len(names) and names=={n:t[0] for n,t in expected[r].items()},'Pin names '+r)
		for pin,(label,want) in expected[r].items():
			key = r+'.'+pin
			require(key in nodes,'Missing pin '+key)
			net,node = nodes[key]
			opened = want=='NC'
			require(node.get('pinfunction','')==(label+'_'+pin if label else ''),'Pin function '+key)
			require(node.get('pintype','').endswith('+no_connect')==opened,'NC flag '+key)
			require((net.startswith('unconnected-') and nets[net]=={key}) if opened else net==want,
				'Pin network '+key)
			checked[key] = net
	require({key for key in nodes if key.split('.')[0] in expected}==checked.keys() and
		len(checked)==sum(map(len,expected.values()))==130,'Missing or extra pins')
	check_nets(nets,values)
	return checked


def position(f,p):
	# 基板上の部品回転を除き、部品面から見た座標をmmで求める。
	a = f.GetOrientationDegrees()%360
	require(a in (0,90,180,270) and f.GetLayer()==k.F_Cu,'Mounting '+f.GetReference())
	point = p.GetPosition()-f.GetPosition()
	x,y = point.x/1e6,point.y/1e6
	for _ in range(int(a/90)):
		x,y = -y,x
	return x,y


def layout():
	# 端子ピッチと四辺の順を部品図から、中心からの列間隔は評価用ランドから取得。
	def qfn(n,r):
		t = [(i-(n-1)/2)*.4 for i in range(n)]
		return [(-r,i) for i in t]+[(i,r) for i in t]+[(r,-i) for i in t]+[(-i,-r) for i in t]+[(0,0)]
	def dual(r,p,n):
		t = [(i-(n-1)/2)*p for i in range(n)]
		return [(-r,i) for i in t]+[(r,-i) for i in t]
	sot = dual(1.05,.95,3)
	return {'U1':qfn(15,3.4375),'U2':dual(2.8,1.27,4),'U3':qfn(5,1.538),
		'U4':sot[:4]+sot[5:],'U5':sot,'L1':[(-1,0),(1,0)],'D1':[(-1.4,0),(1.4,0)],
		'X1':[(-1.1,.85),(1.1,.85),(1.1,-.85),(-1.1,-.85)],
		'D2':[(.915,.55),(.915,-.55),(-.915,-.55),(-.915,.55)]}


def near(a,b):
	# 保存時の1 nmの端数を許す。組立公差ではない。
	return all(abs(x-y)<.0000011 for x,y in zip(a,b,strict=True))


def connector(f,pads):
	require(f.GetOrientationDegrees()==0 and f.GetLayer()==k.F_Cu,'J1 side or rotation')
	names = sorted((n for n in pads if not n.startswith('SH')),key=lambda n:pads[n].GetPosition().x)
	for n,x in zip(names,XS,strict=True):
		p = pads[n]
		w = .6 if abs(x)>2 else .3
		size = p.GetSize()
		require(near(position(f,p),(x,7.415)) and near((size.x/1e6,size.y/1e6),(w,1.15)) and
			p.GetOrientationDegrees()%180==0 and p.GetShape()==k.PAD_SHAPE_RECT and
			p.GetAttribute()==k.PAD_ATTRIB_SMD and set(p.GetLayerSet().Seq())=={k.F_Cu,k.F_Mask,k.F_Paste},
			'J1 land '+n)
	for n,x,y in (('SH1',-5.625,2.1),('SH2',-5.625,6.1),('SH3',5.625,2.1),('SH4',5.625,6.1)):
		p = pads[n]
		d = p.GetDrillSize()
		require(near(position(f,p),(x,y)) and near((d.x/1e6,d.y/1e6),(.6,1.8 if y==2.1 else 1.4)) and
			p.GetOrientationDegrees()%180==0 and p.GetAttribute()==k.PAD_ATTRIB_PTH and
			p.GetDrillShape()==k.PAD_DRILL_SHAPE_OBLONG,'J1 slot '+n)
	return tuple(names)


def geometry(r,f,expected):
	raw = [p for p in f.Pads() if p.GetNumber()]
	pads = {p.GetNumber():p for p in raw}
	require(len(raw)==len(pads) and pads.keys()==expected[r].keys(),'Pad list '+r)
	if r=='J1':
		return connector(f,pads)
	for n,pos in enumerate(layout()[r],1):
		p = pads[str(n)]
		require(near(position(f,p),pos) and p.GetAttribute()==k.PAD_ATTRIB_SMD and p.IsOnLayer(k.F_Cu),
			'Land position '+r+'.'+str(n))


def pcb(board,folder,expected,checked,*,drawing=False):
	values = {}
	nets = defaultdict(set)
	seen = {}
	for f in board.GetFootprints():
		r = f.GetReference()
		require(r not in values,'Duplicate placement '+r)
		values[r] = f.GetValue()
		for p in f.Pads():
			if not p.GetNumber():
				require(not p.IsOnLayer(k.F_Cu),'Unnumbered copper '+r)
				continue
			key = r+'.'+p.GetNumber()
			net = p.GetNetname()
			nets[net].add(key)
			if r in expected:
				require(key not in seen and checked.get(key)==net,'Pad net '+key)
				seen[key] = net
		if r in expected:
			lib = 'FG16' if r=='J1' else 'Astra'
			value,part = PARTS[r][0],footprint(r,drawing)
			require(values[r]==value and f.GetFPID().GetLibNickname()==lib and
				f.GetFPID().GetLibItemName()==part,'PCB type '+r)
			stored = k.FootprintLoad(str(folder/(lib+'.pretty')),part)
			require(stored is not None,'Footprint library '+r)
			actual = geometry(r,f,expected)
			require(actual==geometry(r,stored,expected),'Footprint and board disagree '+r)
			if r=='J1':
				require(f.GetPosition()==k.VECTOR2I(57400000,50000000),'J1 origin')
				order = actual
	require(seen==checked,'Incomplete PCB')
	for key,name in seen.items():
		if name.startswith('unconnected-'):
			require(nets[name]=={key},'Shared NC '+key)
	check_nets(nets,values)
	return order


def report(order,known):
	# 将来ランドが変わったとき、既知不一致の再現と部品図への適合を取り違えない。
	have = {pin:CONTACTS[n][1] for pin,n in zip(DRAWING,order,strict=True)}
	if order!=DRAWING:
		print('STOP: FG C51911911. Per drawing, left to right with USB up:')
		for pin,n,x in zip(DRAWING,order,XS,strict=True):
			print(f'  {x:+5.2f} mm  {pin:6s} {CONTACTS[pin][0]:5s}  PCB {n:6s} {have[pin]}')
	if known:
		require(order==ORIGINAL and have['A6']==have['A7']=='USB_D_N' and
			have['B6']==have['B7']=='USB_D_P' and have['A5']=='NC' and have['B8']=='CC2',
			'Expected original conflicts not reproduced')
		print('Reproduced USB data and CC/SBU conflicts. Do not fabricate.')
	else:
		require(order==DRAWING,'J1 disagrees with FG drawing')
		print('J1 matches the FG drawing. Verify part and lot before any release.')


def main():
	parser = argparse.ArgumentParser()
	parser.add_argument('board',type=Path)
	parser.add_argument('--short',action='store_true')
	parser.add_argument('--annotated',type=Path)
	parser.add_argument('--known-j1-conflict',action='store_true')
	args = parser.parse_args()
	folder = args.board.parent
	expected = pins(args.short)
	xml = ET.parse(folder/'nets.xml')
	drawing = xml.findtext('./components/comp[@ref="J1"]/footprint')=='FG16:FG-C51911911-DWG'
	require(not drawing or args.short and not args.known_j1_conflict,'Use strict mode for USB')
	checked = schematic(xml,expected,drawing=drawing)
	if args.annotated:
		require(schematic(ET.parse(args.annotated),expected,drawing=drawing)==checked,'Annotation changes')
	order = pcb(k.LoadBoard(str(args.board)),folder,expected,checked,drawing=drawing)
	print('FG16: checked 130 numbered contacts, individual NC flags, USB paths, library and PCB land positions')
	report(order,args.known_j1_conflict)


if __name__=='__main__':
	main()

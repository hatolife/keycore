"""0115・0116。固定した全長版から別の33.13 mm評価用プロジェクトを生成する。"""
from hashlib import sha256
import re
import shutil
import uuid

import pcbnew as k

from check_fg16_cut import BOARD, CUT, MM, SHA, rectangle
from check_rp2350ss_fg16 import BASE, MODULE, require

NAME = 'fg16-33-evaluation'
SOURCES = {
	BOARD.name:SHA,
	BASE+'.kicad_sch':'b53a417e14825f4ff79b66314c680df1b639aea9195b1901b9ed5e44a4bd84e0',
	BASE+'.kicad_pro':'39f50d937258146aab869344acb44c93fd0e9737bd4e2f2ad5cc60a829ad2779',
	BASE+'.kicad_dru':'d4ed50b6e865fb77649ecdd5bd2663cc07d4f70f48c9cec2799583030cb34956',
	'Astra.kicad_sym':'1b02bb72a1afd704500e78b7b7e47d2eba8627aeac1cbe61e4371806fe7bf550',
	'Astra.pretty/Header_16.kicad_mod':'18e7667a660d4398d266bea2c1655eb5a52ea03d7fc4b60462392091ec844fbf',
}
REMOVED = {'SW1','SW2','R15','C20','C21','TP3','TP4'}
PADS = {'TP1':(54.44,76.60),'TP2':(55.71,77.87),'TP8':(54.44,77.87),'TP7':(56.98,77.87)}
CONTROLS = {'SWCLK','SWDIO','RUN','USB_BOOT'}
UNUSED = {'GP11','GP12','GP13','GP14'}
VIAS = {
	(58.65,78.5):(58.65,78.55),     # C18.1。
	(63,76.57):(63,76.58),          # R12.1。
	(55.95,60.01):(55.965,60.025),  # R1のGND。
	(59.9,78.68):(60.211,78.579),     # SDA。
	(59.26,78.61):(59.05,79.03),   # SCL。
	(58.68,79.36):(58.65,79.425),  # ENA。
	(61.55,81.97):(59.445,78.55),  # U3.1の2個目をC18.2の直近に移す。
	(61.43,78.52):(61.82,78.54),   # C10.2。
	(61.71,79.3):(61.9,79.3),      # 3V3。
}


def point(x,y):
	return k.VECTOR2I(round(x*MM),round(y*MM))


def xy(p):
	return p.x/MM,p.y/MM


def header_symbol(text):
	# 版を固定したライブラリと回路図内のコピーだけを編集する。
	start = text.index(' (symbol "Header_16"' if ' (symbol "Header_16"' in text else ' (symbol "Astra:Header_16"')
	end = text.index('\n (symbol "',start+1)
	part = text[start:end]
	require(part.count('(pin passive')==16,'Header definition')
	part = part[:part.index('    (pin passive line (at 16.51000 -66.04000')] + '))'
	return (text[:start]+part.replace('-80.01000','-64.77000')+text[end:]).replace('Header_16','Header_13')


def schematic(folder):
	def header_item(m):
		pos = re.search(r'\((?:center|at) [\d.-]+ ([\d.-]+)',m[0])
		return '' if pos and float(pos[1])>31 else m[0]

	def symbol(m):
		ref = re.search(r'property "Reference" "(.*?)"',m[0])[1]
		if ref in REMOVED:
			return ''
		if ref in ('J2','J3'):
			return re.sub(r'\(pin "1[456]" \(uuid "[^"]+"\)\)','',m[0]).replace('1x16 PTH','1x13 PTH')
		return m[0].replace('"TP5"','"TP8"')

	def wiring(m):
		line = m[0]
		pos = re.search(r'\((?:xy|at) ([\d.]+) ([\d.]+)',line)
		if not pos:
			return line
		x,y = map(float,pos.groups())
		# U1のGPIO11〜14は配線もラベルも残さず、NCにする。
		if y in (114.3,119.38,124.46,129.54):
			if x==457.2:
				return f' (no_connect (at {x:.5f} {y:.5f}) '+line[line.index('(uuid '):]
			if x==452.12:
				return ''
		if x>390 and (240<=y<=255 or 290<=y<=310 or (x>460 and y==342.9)):
			return ''
		if x in (102.87,151.13) and y>=360:
			return ''
		if x==427.99 and y==342.9:
			return line.replace('"5V_SYS"','"USB_BOOT"')
		return line

	lib = folder/'Astra.kicad_sym'
	lib.write_text(header_symbol(lib.read_text()))
	footprint = (folder/'Astra.pretty/Header_16.kicad_mod').read_text()
	footprint = re.sub(r'^\t\((?:fp_circle|pad ).*?^\t\)\n',header_item,footprint,flags=re.M|re.S)
	(folder/'Astra.pretty/Header_13.kicad_mod').write_text(footprint.replace('Header_16','Header_13'))
	s = header_symbol((MODULE/(BASE+'.kicad_sch')).read_text())
	s = re.sub(r'^ \(symbol \(lib_id .*?\n  \(instances .*?\n',symbol,s,flags=re.S|re.M)
	s = re.sub(r'^ \((?:wire|junction|global_label|polyline) .*?\n',wiring,s,flags=re.M)
	for old,new in (
		(BASE,NAME),('Breakaway   /   controls','Back-side test pads'),
		('R7 remains on the main board after cutting.','TP8 on USB_BOOT (R7 1k to QSPI_SS).'),
		('16.0 × 40.78','16.0 × 33.13'),
		('cut 33.13 mm   /   rows 1–13 retained   /   21 GPIO after cut','factory outline   /   13 rows   /   21 GPIO'),
		('Six 1.0 mm square pads    /    2.0 mm pitch    /    full board 40.78 mm',
			'Four 1.0 mm square pads    /    1.27 mm grid    /    before carrier assembly'),
		('C20 + C21 DNP','C20 + C21 omitted'),('(text "CUT"','(text "END"'),
		('ASTRA   A2','FG16    SHORT'),('2026-12-13','2026-12-30'),
		('A2-FG16','FG16-33-TEST'),('DESIGN REVIEW','NOT FOR FAB')):
		require(old in s,'Missing drawing note '+old)
		s = s.replace(old,new)
	(folder/(NAME+'.kicad_sch')).write_text(s)


def outline(board):
	for d in list(board.GetDrawings()):
		if d.GetLayerName()=='User.Drawings':
			if d.GetPosition().y<95*MM:
				board.Delete(d)
		elif d.GetLayerName()=='Edge.Cuts':
			if d.GetStart().y>CUT:
				d.SetStart(k.VECTOR2I(d.GetStart().x,CUT))
			if d.GetEnd().y>CUT:
				d.SetEnd(k.VECTOR2I(d.GetEnd().x,CUT))
		elif d.GetPosition().y>CUT:
			board.Delete(d)
	for zone in board.Zones():
		if not zone.GetIsRuleArea():
			zone.Outline().BooleanIntersection(rectangle(CUT))
	for f in list(board.GetFootprints()):
		ref = f.GetReference()
		if ref in REMOVED:
			board.Delete(f)
		elif ref in ('J2','J3'):
			for pad in list(f.Pads()):
				if int(pad.GetNumber())>13:
					f.Delete(pad)
			for d in list(f.GraphicalItems()):
				if d.GetPosition().y>CUT:
					f.Delete(d)
			f.SetFPID(k.LIB_ID('Astra','Header_13'))
			f.SetValue('1x13 PTH')
		elif ref.startswith('TP'):
			if ref=='TP5':
				ref = 'TP8'
				f.SetReference(ref)
				f.FindPadByNumber('1').SetNet(board.FindNet('USB_BOOT'))
			f.Flip(f.GetPosition(),k.FLIP_DIRECTION_LEFT_RIGHT)
			f.SetPosition(point(*PADS[ref]))
		elif ref=='R12':
			f.SetPosition(point(63,75.55))
		elif ref=='U3':
			f.SetPosition(point(60.58,80.68))
		elif ref=='C18':
			f.SetPosition(point(59.2,78.03))


def reroute(board):
	# 切断線の下、廃止する端子からの枝と、U3周辺で引き直す部分だけを取り除く。
	fanout = {(63,81.41),(63.17,81.41),(61.43,78.52),(61.259999,78.52),
		(59.76,78.03),(59.995,78.03),(60.275,78.31),(60.275,78.52)}
	moved = set()
	for t in list(board.GetTracks()):
		n = t.GetNetname()
		layer = t.GetLayer()
		bottom = t.GetBoundingBox().GetBottom()
		a,c = xy(t.GetStart()),xy(t.GetEnd())
		if n in CONTROLS and bottom<78*MM and layer==k.F_Cu:
			continue
		if (n in UNUSED or n in CONTROLS or bottom>CUT or
			(n=='5V_SYS' and layer==k.B_Cu and bottom>62*MM) or
			(n=='GND' and a in ((63.55,81.03),(63,79.52),(63.2,79.52)))):
			board.Delete(t)
			continue
		if isinstance(t,k.PCB_VIA):
			if a in VIAS:
				t.SetPosition(point(*VIAS[a]))
				moved.add(a)
			continue
		if (n=='SE_SCL' and (layer==k.F_Cu and a[1]>78 or c==(59.26,78.61)) or
			n=='SE_SDA' and layer in (k.In1_Cu,k.F_Cu) and a[1]>=77.98 or
			n=='SE_ENA' and max(a[1],c[1])>79 or
			n=='GND' and layer==k.F_Cu and (a in fanout or a[0]==61.838 and a[1]>81.5) or
			n=='3V3' and layer==k.F_Cu and 57.6<=a[0]<=59.0 and 80<=a[1]<81.41 or
			n=='3V3' and layer==k.B_Cu and a[0]==61.99 and a[1]>=77.38 or
			n=='SE_VCC' or n=='1V1' and a[1]==78.03):
			board.Delete(t)
			continue
		for (x,y),put in ((a,t.SetStart),(c,t.SetEnd)):
			if (x,y) in VIAS and (x,y) in ((58.65,78.5),(63,76.57),(55.95,60.01)):
				put(point(*VIAS[x,y]))
			elif n in ('3V3','SE_SDA') and (x,y) in ((63,76.1),(63,75.1)):
				put(point(x,y-.05))
			elif n=='3V3' and (x,y)==(62.19,77.38):
				put(point(62.20,77.38))
			elif n=='GND' and layer==k.F_Cu and 58.7<=x<=61.84 and 80.8<=y<=82.358:
				put(point(x+.28,y-.14))
	require(moved==VIAS.keys(),'Via count or position')

	def emit(net,layer,width,*path):
		for a,c in zip(path,path[1:]):
			t = k.PCB_TRACK(board)
			t.SetStart(point(*a))
			t.SetEnd(point(*c))
			t.SetNet(board.FindNet(net))
			t.SetLayer(layer)
			t.SetWidth(round(width*MM))
			key = f'keycore-fg16-short/{layer}/{net}/{width}/{a}/{c}'
			t.SetUuid(k.KIID(str(uuid.uuid5(uuid.NAMESPACE_URL,key))))
			board.Add(t)

	F,B=k.F_Cu,k.B_Cu
	emit('GND',F,.18,(59.7,78.03),(59.7,78.295),(59.445,78.55))
	emit('1V1',F,.18,(58.70,78.03),(58.70,78.09),(58.65,78.14))
	emit('SE_SDA',F,.12,(60.18,79.142),(60.18,78.61),(60.211,78.579))
	emit('SE_SDA',k.In1_Cu,.12,(59.65,77.98),(59.65,78.018),(60.211,78.579))
	emit('SE_SCL',F,.12,(57.72,79.03),(59.668,79.03),(59.78,79.142))
	emit('SE_SCL',B,.12,(59.26,77.7),(59.05,77.91),(59.05,79.03))
	emit('SE_ENA',B,.12,(58.02,78.7),(58.02,78.795),(58.65,79.425))
	emit('SE_ENA',F,.12,(58.65,79.425),(58.65,79.64),(58.89,79.88),(59.042,79.88))
	emit('3V3',F,.15,(57.72,80.03),(57.985,80.03),(58.235,80.28),(59.042,80.28))
	emit('3V3',F,.12,(58.235,80.28),(58.235,81.405),(57.77,81.87))
	emit('3V3',B,.2,(61.99,77.38),(62.29,77.68),(62.29,78.91),(61.90,79.30))
	emit('GND',F,.18,(62.118,81.48),(62.118,81.932),(61.97,82.08))
	emit('SE_VCC',F,.13,(59.042,81.48),(59.042,82.4),(59.392,82.75),(60.58,82.75))
	emit('SE_VCC',F,.15,(60.58,82.218),(60.58,82.75))
	emit('GND',F,.18,(61.74,78.04),(61.74,78.46),(61.82,78.54))
	# J3.12は左と下の2方向でF.CuのGNDに接続する。
	emit('GND',F,.30,(64.40,79.32),(62.95,79.32))
	emit('GND',F,.30,(64.4,79.32),(64.4,80.58))
	# 背面にはペーストなしの4端子だけを引き出す。
	emit('SWCLK',B,.10,(57.8,76.3),(57.8,76.62),(57.57,76.85),(54.69,76.85),(54.44,76.6))
	emit('SWDIO',B,.10,(58.2,75.81),(58.2,76.75),(57.87,77.08),(56.50,77.08),(55.71,77.87))
	emit('RUN',B,.10,(58.6,76.3),(58.6,76.65),(57.38,77.87),(56.98,77.87))
	emit('USB_BOOT',B,.12,(53.36,77.35),(53.92,77.35),(54.44,77.87))
	for index in range(11,15):
		board.FindNet(f'GP{index}').SetNetname(f'unconnected-(U1A-GPIO{index}-Pad{index+4})')


def generate(folder,*,regulator=False,usb=False):
	require(not usb or regulator,'Start USB variant from REG')
	require(not any(folder.iterdir()),'Use an empty working directory')
	for name,digest in SOURCES.items():
		require(sha256((MODULE/name).read_bytes()).hexdigest()==digest,'Review changed '+name)
	for p in MODULE.iterdir():
		if p.suffix in ('.kicad_pro','.kicad_dru','.kicad_sym') or p.name.endswith('-lib-table'):
			shutil.copyfile(p,folder/p.name.replace(BASE,NAME))
		elif p.suffix=='.pretty':
			shutil.copytree(p,folder/p.name)
	name = NAME
	if regulator:
		import fg16_regulator as power
		name = power.NAME
		for ext in ('.kicad_pro','.kicad_dru'):
			(folder/(NAME+ext)).rename(folder/(name+ext))
	project = folder/(name+'.kicad_pro')
	project.write_text(project.read_text().replace('rp2350ss.kicad_pro',project.name))
	schematic(folder)
	if regulator:
		sch = (folder/(NAME+'.kicad_sch')).rename(folder/(name+'.kicad_sch'))
		s = sch.read_text()
		for old,new in ((NAME,name),('FG16-33-TEST','FG16-33-REG'),('FG16    SHORT','FG16    REG'),
			('dot on pin 1 (1V1), toward USB','dot on pin 1 (1V1), left with USB up')):
			require(old in s,'Missing regulator note '+old)
			s = s.replace(old,new)
		sch.write_text(s)
	# LoadBoardが付随ファイルを作っても原本側を変更しない。
	path = folder/(name+'.kicad_pcb')
	shutil.copyfile(BOARD,path)
	if usb:
		import fg16_j1 as connector
		path = connector.project(folder,name)
	board = k.LoadBoard(str(path))
	outline(board)
	reroute(board)
	board.GetTitleBlock().SetTitle('KeyCore FG16 33.13 mm / EVALUATION ONLY / NOT FOR FAB')
	if regulator:
		power.reroute(board)
	board.GetTitleBlock().SetRevision('FG16-33-REG' if regulator else 'FG16-33-TEST')
	if usb:
		connector.reroute(board)
	board.BuildConnectivity()
	filler = k.ZONE_FILLER(board)
	require(filler.Fill(board.Zones()),'Refill failed')
	require(k.SaveBoard(str(path),board,True),'Save failed')
	return path

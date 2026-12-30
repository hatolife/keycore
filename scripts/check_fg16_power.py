"""0115。表面の銅箔、GNDへの出口、直下の銅箔、FB専用配線を調べる。"""
from math import dist
import runpy
import shutil

import pcbnew as k

from check_fg16_cut import BOARD, MM, copper
from check_rp2350ss_fg16 import MODULE, require
from fg16_short import point, xy

F = k.F_Cu
GROUND = {(60.43,68.08),(60.43,68.61)}
FILTER = (61.13,67.94)
QFN = (57.92,71.65)
OUT = {(58.655,66.69),(58.655,67.26)}
ROUTES = ('VREG_LX','VREG_AVDD','USB_D_P','USB_D_N','ESD_P','ESD_N','USB_DP','USB_DM',
	'XIN','XOUT','XTAL_OUT','QSPI_SCLK','QSPI_SS','QSPI_SD0','QSPI_SD1','QSPI_SD2','QSPI_SD3')


def box(x1,y1,x2,y2):
	p = k.SHAPE_POLY_SET()
	p.NewOutline()
	for x,y in ((x1,y1),(x2,y1),(x2,y2),(x1,y2)):
		p.Append(point(x,y))
	return p


def intersection(a,b):
	p = k.SHAPE_POLY_SET()
	p.BooleanIntersection(a,b)
	return p


def component(poly,pos):
	hits = [i for i in range(poly.OutlineCount()) if poly.Contains(pos,i)]
	require(len(hits)==1,'Unknown island at '+str(xy(pos)))
	return hits[0]


def island(shapes,centres,net,ref):
	p = shapes[F,net]
	start, = (pos for name,pos,ls in centres[net] if name==ref and F in ls)
	i = component(p,start)
	return {name or xy(pos) for name,pos,ls in centres[net] if F in ls and p.Contains(pos,i)}


def paths(board,shapes):
	# 各ネットの全配線区間の総和。分岐も数え、パッド内とビア内の経路は含めない。
	for net in ROUTES:
		items = [t for t in board.GetTracks() if t.GetNetname()==net]
		tracks = [t for t in items if not isinstance(t,k.PCB_VIA)]
		require(tracks,'No tracks '+net)
		layers = sorted({t.GetLayerName() for t in tracks})
		length = sum(t.GetLength() for t in tracks)/MM
		# F.Cuの配線図形だけをIn1のGNDへ投影する。パッドとビアは含めない。
		traces = k.SHAPE_POLY_SET()
		for t in tracks:
			if t.GetLayer()==F:
				p = k.SHAPE_POLY_SET()
				t.TransformShapeToPolygon(p,F,0,200,k.ERROR_INSIDE)
				traces.BooleanAdd(p)
		traces.BooleanSubtract(shapes[k.In1_Cu,'GND'])
		gap = traces.Area()/MM**2
		yield net,length,','.join(layers),len(items)-len(tracks),gap


def audit(board,shapes,centres,*,regulator):
	def group(net,ref):
		return island(shapes,centres,net,ref)
	c4 = group('GND','C4.2')
	c5 = group('GND','C5.2')
	c6 = group('GND','C6.2')
	lx = shapes[F,'VREG_LX']
	require(group('VREG_LX','L1.2')=={'L1.2','U1.48'},'LX must stay on front')
	require(group('VREG_AVDD','C6.1')=={'R5.2','C6.1','U1.46'},'R5 filter')
	require(group('3V3','C4.1')=={'C4.1','U1.49',(59.0,71.49)},'CIN path')
	for ref,value in (('L1','3.3uH'),('R5','33R'),('C4','4.7u'),('C5','4.7u'),('C6','4.7u'),('C18','4.7u')):
		f = board.FindFootprintByReference(ref)
		require(f.GetLayer()==F and f.GetValue()==value,'Regulator component '+ref)
	dots = [xy(d.GetCenter()) for d in board.FindFootprintByReference('L1').GraphicalItems()
		if d.GetLayer()==k.F_Fab and d.GetShape()==k.SHAPE_T_CIRCLE]
	p1,p2 = (xy(board.FindFootprintByReference('L1').FindPadByNumber(i).GetPosition()) for i in ('1','2'))
	require(len(dots)==1 and dist(dots[0],p1)<dist(dots[0],p2),'Inductor orientation')
	under = {}
	for (layer,net),p in shapes.items():
		if layer==F:
			continue
		overlap = intersection(p,lx)
		if overlap.OutlineCount():
			under[board.GetLayerName(layer),net] = overlap.Area()/MM**2
	if not regulator:
		require(c4=={'C4.2','U1.47',(59.8,70.985)} and c4!=c5 and c5==c6,'Base ground paths')
		require(group('1V1','U1.50')=={'U1.50',(58.6,71.01)},'Base FB')
		require(p1==(60.25,65.69) and p2==(60.25,67.69),'Base L1')
		require(len(under)==3,'Recheck original LX overlap')
		print('Base LX overlap (mm^2)',under)
		return
	require(p1==(59.42,66.61) and p2==(61.42,66.61) and dots[0][1]>p1[1],'L1 dot must face lower left')
	require(c4==c5=={'C4.2','C5.2','U1.47'}|GROUND,'High-current ground island')
	require(FILTER in c6 and not c4.intersection(c6),'Separate CFILT return')
	require(QFN in group('GND','U1.61'),'QFN return')
	require(group('1V1','C5.1')=={'U1.50','L1.1','C5.1'}|OUT,'Output and FB path')
	require(not under,'Copper below LX')
	# ランドを含むL1の矩形全体。インダクターの直下も確認する。
	footprint = box(58.92,65.81,61.92,67.41)
	for (layer,net),p in shapes.items():
		if layer!=F or net not in ('1V1','VREG_LX'):
			require(not intersection(p,footprint).OutlineCount(),'Copper below L1 '+net)
	# この矩形の内側だけでQFNのビアに戻れることを確認。穴は接続中心として扱う。
	ground = intersection(shapes[k.In1_Cu,'GND'],box(57.1,67.55,61.49,72.15))
	ground.Deflate(150000,k.CORNER_STRATEGY_ROUND_ALL_CORNERS,1000)
	require(len({component(ground,point(*p)) for p in GROUND|{FILTER,QFN}})==1,'Narrow In1 return')
	for net,length,layers,vias,gap in paths(board,shapes):
		if net in ('ESD_P','ESD_N','USB_DP','USB_DM'):
			require(layers=='F.Cu' and vias==0 and gap==0,'USB return '+net)
		if net=='VREG_LX':
			require(layers=='F.Cu' and vias==0 and length<4.95,'LX length')
	print('REG ground pair, independent CFILT, direct FB, In1 return and L1 copper exclusion OK')


def usb_reference(board,shapes):
	# D−は全て表面。D+のIn1の開口は分岐ビアの周囲だけに限定する。
	for name,length,layers,vias,gap in paths(board,shapes):
		if name=='USB_D_N':
			require(gap==0 and vias==0 and layers=='F.Cu' and length<4.8,'D- return')
		if name=='USB_D_P':
			require(gap<.215 and vias==2 and layers=='F.Cu,In2.Cu' and length<4.36,'D+ return')
	positions = {(56.78,58.30),(57.78,58.30)}
	allowed = k.SHAPE_POLY_SET(shapes[k.In1_Cu,'GND'])
	for x,y in positions:
		allowed.BooleanAdd(box(x-.39,y-.39,x+.39,y+.39))
	for t in board.GetTracks():
		if t.GetNetname()!='USB_D_P':
			continue
		if isinstance(t,k.PCB_VIA):
			require(xy(t.GetStart()) in positions,'D+ via')
			positions.remove(xy(t.GetStart()))
		elif t.GetLayer()==F:
			p = k.SHAPE_POLY_SET()
			t.TransformShapeToPolygon(p,F,0,200,k.ERROR_INSIDE)
			p.BooleanSubtract(allowed)
			require(not p.OutlineCount(),'D+ return outside via region')
	require(not positions,'Missing D+ via')


def compare(work,board,*,usb=False):
	# 原本へのローカル設定ファイルの書き出しを回避する。
	source = work/'baseline.kicad_pcb'
	shutil.copyfile(BOARD,source)
	base = k.LoadBoard(str(source))
	source.unlink()
	panels = []
	lines = ['layout,net,track_sum_mm,track_layers,vias,front_without_In1_GND_mm2']
	for label,b in [('40',base),('33-USB' if usb else '33-REG',board)]:
		shapes,centres = copper(b)
		audit(b,shapes,centres,regulator=b is board)
		if usb and b is board:
			usb_reference(b,shapes)
		for net,length,layers,vias,gap in paths(b,shapes):
			lines.append(f'{label},{net},{length:.5f},"{layers}",{vias},{gap:.6f}')
		panels.append((b,shapes,centres))
	(work/'paths.csv').write_text('\n'.join(lines)+'\n')
	(work/'power.svg').write_text(render(panels))


def render(panels):
	# 表示座標はKiCadと同じ。両図ともUSBを上にした部品面視。
	poly_path = runpy.run_path(str(MODULE.parent/'render-direct-labels.py'))['poly_path']
	colors = {'GND':'#64c8b7','1V1':'#e9b559','3V3':'#f08878','VREG_LX':'#ad90f3',
		'VREG_AVDD':'#77bbff','USB_DP':'#b3da83','USB_DM':'#b3da83'}
	out = ['''<svg xmlns="http://www.w3.org/2000/svg" width="1460" height="1172" viewBox="0 0 1460 1172" role="img">
<title>FG16 内蔵レギュレーターの配置比較</title>
<desc>部品面。USBを上にした同じ縮尺。右の新案ではC5とC4が隣り合い、GNDをビア2個で内層へ戻す。</desc>
<style>text{font-family:"Noto Sans CJK JP","Yu Gothic",sans-serif;fill:#e5eff7}
.title{font-weight:700;font-size:33px}.label{font-size:23px;font-weight:700}
.note{font-size:19px;fill:#bed1dd}.id{font-family:monospace;font-size:.201px;font-weight:bold;fill:#fff;
paint-order:stroke;stroke:#101d2e;stroke-width:.062px;stroke-linejoin:round;text-anchor:middle}</style>
<rect width="1460" height="1172" fill="#0b1727"/>
<text x="46" y="58" class="title">FG16　内蔵レギュレーターの配置</text>
<text x="1414" y="54" class="note" text-anchor="end">F.Cu　部品面視　↑ USB　／　評価専用・製造不可</text>''']
	for index,net in enumerate(('GND','1V1','3V3','VREG_LX','VREG_AVDD','USB_DP')):
		x = 48+index*193
		name = 'USB D±' if net=='USB_DP' else net
		out.append(f'<circle cx="{x+8}" cy="107" r="8" fill="{colors[net]}"/>')
		out.append(f'<text x="{x+30}" y="114" class="note">{name}</text>')
	out.append('<circle cx="1217" cy="107" r="8" fill="#0c2032" stroke="#dbedf2" stroke-width="3"/>'
		'<text x="1242" y="114" class="note">ビアの穴</text>')
	for i,(board,shapes,centres) in enumerate(panels):
		x = 40+710*i
		heading = ('現行版　40.78 mm','電源再配置案　33.13 mm')[i]
		out.append(f'<text x="{x+4}" y="175" class="label">{heading}</text>')
		out.append(f'<svg x="{x}" y="202" width="668" height="793" viewBox="57.13 63.61 6.68 7.93" overflow="hidden">')
		out.append('<rect x="57.13" y="63.61" width="6.68" height="7.93" fill="#16293d"/>')
		clip = box(57.13,63.61,63.81,71.54)
		for (layer,net),data in sorted(shapes.items()):
			if layer!=F:
				continue
			p = intersection(data,clip)
			if p.OutlineCount():
				col = colors.get(net,'#405567')
				out.append(f'<path fill-rule="evenodd" fill="{col}" d="{poly_path(p)}"/>')
		for contacts in centres.values():
			for ref,pos,layers in contacts:
				if ref or F not in layers or not clip.Contains(pos):
					continue
				a,b = xy(pos)
				out.append(f'<circle cx="{a}" cy="{b}" r=".1" fill="#0b1727" stroke="#e0f0f7" stroke-width=".015"/>')
		for f in sorted(board.GetFootprints(),key=lambda f:f.GetReference()):
			ref = f.GetReference()
			if ref not in ('L1','R3','R4','C4','C5','C6','R5','C14','C12','U1'):
				continue
			a,b = xy(f.GetPosition())
			if ref=='U1':
				for pin,name in enumerate(('AV','PG','LX','IN','FB'),46):
					u,v = xy(f.FindPadByNumber(str(pin)).GetPosition())
					out.append(f'<text class="id" x="{u}" y="{v+.07}">{name}</text>')
				continue
			for g in f.GraphicalItems():
				if g.GetLayer()!=k.F_Fab:
					continue
				if g.GetShape()==k.SHAPE_T_CIRCLE:
					c,d = xy(g.GetCenter())
					out.append(f'<circle cx="{c}" cy="{d}" r=".092" fill="#fff" stroke="#102030" stroke-width=".035"/>')
				if g.GetShape()==k.SHAPE_T_RECT:
					l,t = xy(g.GetStart())
					r,h = xy(g.GetEnd())
					out.append(f'<rect x="{min(l,r)}" y="{min(t,h)}" width="{abs(l-r)}" height="{abs(h-t)}" '
						'stroke="#fff" stroke-width=".017" fill="#112233" fill-opacity=".42"/>')
			out.append(f'<text class="id" x="{a}" y="{b+.075}">{ref}</text>')
		out.append('</svg>')
		for j,line in enumerate((('L1の印はUSB側。C4とC5のGNDは表面で別々。',
			'C5のGNDはC6と同じ表面の銅箔につながる。'),
			('L1の印は左下。C4とC5のGNDは隣接ビア2本に集約。',
			'C6は独立したビアを持ち、C5からFBに直接配線。'))[i]):
			out.append(f'<text x="{x+5}" y="{1033+33*j}" class="note">{line}</text>')
	out.append('''<path d="M45 1100H1413" stroke="#395169"/>
<text x="45" y="1141" class="note">U1の端子　FB 50　IN 49　LX 48　PG 47　AV 46　　　白点はL1の向き。電源品質と実装条件は未確認。全長版は切断不可。</text>
</svg>''')
	return '\n'.join(out)+'\n'

"""0115。FG16の評価用にC4・C5とU1の帰還を引き直す。全長製造版には適用しない。"""
import uuid

import pcbnew as k

from check_fg16_cut import MM
from check_rp2350ss_fg16 import require
from fg16_short import point, xy

NAME = 'fg16-33-regulator'


def reroute(board):
	F,B = k.F_Cu,k.B_Cu
	# L1は図26と同じく、左が1V1。手前のC5をC4と同じ向きに置く。
	for ref,x,y,deg in [
		('C14',60.12,65.11,0),('R3',57.94,64.49,-90),('R4',58.76,64.49,-90),
		('L1',60.42,66.61,0),('C5',59.4,68.18,0),
		('C6',62.4,67.88,90),('R5',61.90,69.24,0)]:
		f = board.FindFootprintByReference(ref)
		f.SetOrientationDegrees(deg)
		f.SetPosition(point(x,y))
	changed = 0
	for z in board.Zones():
		if z.GetZoneName().startswith('L1'):
			changed += 1
			if z.IsOnLayer(F):
				pts = [(58.34,65.59),(62.1,65.59),(62.1,68.05),(60.84,68.05),(60.84,70.6),(58.34,70.6)]
			else:
				pts = [(58.91,65.77),(61.96,65.77),(61.96,67.46),(60.42,67.46),(60.05,67.83),
					(59.67,67.83),(59.56,67.94),(59.56,70.67),(59.24,70.67),(59.24,67.78),(59.56,67.46),(58.91,67.46)]
			p = z.Outline()
			p.RemoveAllContours()
			p.NewOutline()
			for x,y in pts:
				p.Append(point(x,y))
	require(changed==2,'L1 keepout count')

	def ident(t,s):
		t.SetUuid(k.KIID(str(uuid.uuid5(uuid.NAMESPACE_URL,'fg16-power/'+s))))

	def trace(net,l,w,*path):
		for a,c in zip(path,path[1:]):
			t = k.PCB_TRACK(board)
			t.SetStart(point(*a))
			t.SetEnd(point(*c))
			t.SetNet(board.FindNet(net))
			t.SetLayer(l)
			t.SetWidth(round(w*MM))
			ident(t,f'{l}/{net}/{w}/{a}/{c}')
			board.Add(t)

	# 基板の版はfg16_short.generateで固定する。移動した部品の配線だけを取り除く。
	removed = [0,0]
	for t in list(board.GetTracks()):
		a,c = xy(t.GetStart()),xy(t.GetEnd())
		n = t.GetNetname()
		l = t.GetLayer()
		if isinstance(t,k.PCB_VIA):
			if a in ((59.8,70.985),(61.41,66.53),(59.09,66.25),(61.41,67.35),(61.29,64.85)):
				removed[0] += 1
				board.Delete(t)
			continue
		if (n in ('VREG_AVDD','VREG_LX','USB_DP','USB_DM') or
			n in ('ESD_P','ESD_N') and max(a[1],c[1])>63.3 or
			n=='3V3' and a in [(59.47,64.75),(58.84,64.75),(60.9,69.89),(60.9,69.23)] or
			n=='GND' and l==F and a in [(61.95,66.53),(59.8,70.2125),(59.8,69.22),(58.84,65.71),(58.84,66.0),(61.95,67.35),(59.9,69.12)] or
			n=='1V1' and (l==F and a[1]<71.2 or l==B and min(a[1],c[1])<72.08)):
			removed[1] += 1
			board.Delete(t)
	require(removed==[5,44],'Review base regulator routing')

	def via(n,x,y):
		v = k.PCB_VIA(board)
		v.SetPosition(point(x,y))
		v.SetNet(board.FindNet(n))
		v.SetLayerPair(F,B)
		v.SetDrill(200000)
		v.SetWidth(450000)
		ident(v,f'{n}/{x}/{y}')
		board.Add(v)

	# C14とUSBデータ対をL1の外へ移す。
	via('GND',61.20,65.11)
	trace('GND',F,.2,(60.6,65.11),(61.2,65.11),(61.75,64.56),(61.75,64.07))
	trace('3V3',F,.2,(59.64,65.11),(60.15,64.6),(60.15,64.07))
	trace('ESD_P',F,.165,(57.82,63.3),(57.82,63.7),(57.94,63.82),(57.94,63.99))
	trace('ESD_N',F,.165,(58.22,63.08),(58.22,63.28),(58.76,63.82),(58.76,63.99))
	trace('USB_DP',F,.165,(57.94,64.99),(57.94,65.25),(57.79,65.40),(57.79,69.62),(57.8,69.63),(57.8,70.2125))
	trace('USB_DM',F,.165,(58.76,64.99),(58.76,65.25),(58.12,65.89),(58.12,69.65),(58.2,69.73),(58.2,70.2125))

	# C5から専用の表層配線でFBへ。1V1負荷へは隣接2ビアで裏面へ出す。
	trace('VREG_LX',F,.2,(59.4,70.2125),(59.4,67.77),(59.56,67.61),(60.05,67.61),(61.05,66.61),(61.42,66.61))
	trace('1V1',F,.34,(59.42,66.61),(59.42,67.17),(58.9,67.69),(58.9,68.18))
	trace('1V1',F,.14,(58.9,68.18),(58.655,68.18),(58.415,68.42),(58.415,69.54),(58.6,69.725),(58.6,70.2125))
	for y in (66.69,67.26):
		via('1V1',58.655,y)
		trace('1V1',F,.28,(58.655,y),(59.42,y))
	trace('1V1',B,.30,(58.655,66.69),(58.655,67.26),(58.6,67.315),(58.6,71.01),(59.96,71.01),(60.62,71.67),(60.62,72.95))

	# C4とC5とPGNDの島にビアを2本。AVDDのC6は別のビアへ。
	trace('GND',F,.24,(59.8,70.2125),(59.8,69.22),(59.9,69.12))
	trace('GND',F,.38,(59.9,69.12),(59.9,68.18))
	for y in (68.08,68.61):
		via('GND',60.43,y)
	trace('GND',F,.32,(59.90,68.18),(60.33,68.18),(60.43,68.08),(60.43,68.61),(59.9,68.61))
	via('GND',61.13,67.94)
	trace('GND',F,.22,(62.4,67.38),(61.84,67.94),(61.13,67.94))
	trace('VREG_AVDD',F,.15,(60.2,70.2125),(60.2,69.73),(60.43,69.50),(60.43,69.06),(60.69,69.06),(61.37,68.38),(62.4,68.38),(62.4,69.24))
	trace('3V3',F,.16,(61.40,69.24),(61.40,69.39),(60.83,69.96))

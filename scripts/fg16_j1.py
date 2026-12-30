"""0115〜0117。FGの部品図を仮定した評価案に限ってJ1のランド割当と接続を変更する。"""
from hashlib import sha256
import re
import uuid

import pcbnew as k

from check_fg16_cut import MM
from check_rp2350ss_fg16 import require
from fg16_short import point

NAME = 'fg16-33-usb'
REV = 'FG16-33-USB'
LAND = 'FG-C51911911-DWG'
# 開口が上。機器側F.Cuから見た順序。検査時はメーカー図から逆順に読む。
ORDER = 'A12B1 A9B4 B5 A8 B6 A7 A6 B7 A5 B8 A4B9 A1B12'.split()


def project(folder,base):
	lib = folder/'FG16.kicad_sym'
	fp = folder/'FG16.pretty/FG-C51911911.kicad_mod'
	require(sha256(lib.read_bytes()).hexdigest()=='ab339d1bd9911a9da3bfeb143eb00ee0a608cc9ef57b7deb4a7733470932580e'
		and sha256(fp.read_bytes()).hexdigest()=='c8c6ac514af07a7d20ccab34063fa784d75fb70186d602cae34fc538c6c7f7f8',
		'Review FG connector sources')
	# 同じ品番の旧版と異なるフットプリント名で保存し、元版の一括更新を避ける。
	raw = fp.read_text().replace('(footprint "FG-C51911911"',f'(footprint "{LAND}"')
	xs = sorted(float(x) for x in re.findall(r'\(at ([-0-9.]+) 7\.415\)',raw))
	for pin,x in zip(ORDER,xs,strict=True):
		raw,n = re.subn(r'(\(pad "'+pin+r'" smd rect\s+\(at )[-0-9.]+ ',rf'\g<1>{x} ',raw)
		require(n==1,'Missing FG pad '+pin)
	fp.rename(fp.with_name(LAND+'.kicad_mod')).write_text(raw)
	for ext in ('.kicad_pro','.kicad_sch','.kicad_dru','.kicad_pcb'):
		p = (folder/(base+ext)).rename(folder/(NAME+ext))
		if ext in ('.kicad_pro','.kicad_sch'):
			p.write_text(p.read_text().replace(base,NAME))
	sch = folder/(NAME+'.kicad_sch')
	for p in (lib,sch):
		old = '"Footprint" "FG16:FG-C51911911"'
		s = p.read_text()
		require(old in s,'J1 footprint property')
		p.write_text(s.replace(old,f'"Footprint" "FG16:{LAND}"'))
	s = sch.read_text()
	for old,new in (('FG16-33-REG',REV),('FG16    REG','FG16    USB'),
			('01    /    USB-C   +   ESD','01    /    USB-C   +   ESD     /     Check J1 contacts on sample')):
		require(old in s,'USB annotation '+old)
		s = s.replace(old,new)
	sch.write_text(s)
	return folder/(NAME+'.kicad_pcb')


def reroute(board):
	j = board.FindFootprintByReference('J1')
	j.SetFPID(k.LIB_ID('FG16',LAND))
	positions = sorted(p.GetPosition().x for p in j.Pads() if not p.GetNumber().startswith('SH'))
	for pin,x in zip(ORDER,positions,strict=True):
		j.FindPadByNumber(pin).SetPosition(k.VECTOR2I(x,57415000))
	# 端子名とCC1/CC2の対応も保存する。両プルダウンの値は同じ。
	r1,r2 = (board.FindFootprintByReference(r) for r in ('R1','R2'))
	a,b = r1.GetPosition(),r2.GetPosition()
	r1.SetPosition(b)
	r2.SetPosition(a)
	count = 0
	for t in list(board.GetTracks()):
		net = t.GetNetname()
		near = net=='CC2' and not isinstance(t,k.PCB_VIA) and t.GetLayer()==k.F_Cu and t.GetStart().x<60*MM
		if net in ('USB_D_P','USB_D_N') or near:
			board.Delete(t)
			count += 1
		elif net in ('CC1','CC2'):
			t.SetNet(board.FindNet('CC1' if net=='CC2' else 'CC2'))
	require(count==19,'USB route source count '+str(count))
	def place(t,net,tag):
		t.SetNet(board.FindNet(net))
		t.SetUuid(k.KIID(str(uuid.uuid5(uuid.NAMESPACE_URL,f'fg16-usb/{net}/{tag}'))))
		board.Add(t)
	def trace(net,*path,layer=k.F_Cu,width=.165):
		for a,b in zip(path,path[1:]):
			t = k.PCB_TRACK(board)
			t.SetStart(point(*a))
			t.SetEnd(point(*b))
			t.SetLayer(layer)
			t.SetWidth(round(width*MM))
			place(t,net,f'{layer}/{a}/{b}')

	# B6からU5.6へ表面。A6とB6は既存のIn2を使い、分岐を1.00 mmに縮める。
	for source,x in ((56.65,56.78),(57.65,57.78)):
		v = k.PCB_VIA(board)
		v.SetPosition(point(x,58.30))
		v.SetLayerPair(k.F_Cu,k.B_Cu)
		v.SetDrill(200000)
		v.SetWidth(450000)
		place(v,'USB_D_P',f'{x}/58.30')
		trace('USB_D_P',(source,57.415),(source,57.99),(x,round(57.99+x-source,3)),(x,58.30))
	trace('USB_D_P',(56.78,58.30),(57.78,58.30),layer=k.In2_Cu)
	trace('USB_D_P',(56.78,58.30),(56.59,58.49),(56.59,59.695))
	# D−を表面で分岐し、A5を右のプルダウンへ導く。
	trace('USB_D_N',(57.15,57.415),(57.15,57.99),(57.28,58.12),(57.28,58.55),(57.55,58.82),(58.11,58.82),(58.28,58.65))
	trace('USB_D_N',(58.15,57.415),(58.15,57.99),(58.28,58.12),(58.28,58.65),(58.49,58.86),(58.49,59.695))
	trace('CC1',(58.65,57.415),(58.65,58.29),(59.1,58.74),width=.14)
	board.GetTitleBlock().SetRevision(REV)

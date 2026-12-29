#!/usr/bin/env python3
"""0115/0116。全長版の保存済み銅箔を切断したときの接続と露出を調べる。"""
import argparse
from collections import defaultdict
from fractions import Fraction
from hashlib import sha256

import pcbnew as k

from check_rp2350ss_fg16 import BASE, MODULE, require

BOARD = MODULE/(BASE+'.kicad_pcb')
SHA = 'cc1d020dc38e8fe63ad50d8f2481d7c63b3cdcc6a5d4ada1e90bd95be22b48de'
LAYERS = (k.F_Cu,k.In1_Cu,k.In2_Cu,k.B_Cu)
UM = 1000
MM = 1000*UM
CUT = 83130*UM
LEFT = 49400*UM
RIGHT = 65400*UM


def rectangle(y):
	p = k.SHAPE_POLY_SET()
	p.NewOutline()
	for x,v in ((LEFT,0),(RIGHT,0),(RIGHT,y),(LEFT,y)):
		p.Append(x,v)
	return p


def intervals(poly,y):
	"""水平線と交差する各外周と穴を走査。下端を含めず、同じ頂点の二重計数を避ける。"""
	xs = []
	for i in range(poly.OutlineCount()):
		for path in [poly.COutline(i)]+[poly.CHole(i,j) for j in range(poly.HoleCount(i))]:
			a = path.CPoint(path.PointCount()-1)
			for j in range(path.PointCount()):
				b = path.CPoint(j)
				if (a.y<=y<b.y) or (b.y<=y<a.y):
					xs.append(a.x+Fraction((b.x-a.x)*(y-a.y),b.y-a.y))
				a = b
	xs.sort()
	require(len(xs)%2==0,'Open copper path')
	return [(l,r) for l,r in zip(xs[::2],xs[1::2]) if l<r]


def union(parts):
	# 大きいベタと小さなビアの反復演算を避ける。
	while len(parts)>1:
		for a,b in zip(parts[::2],parts[1::2]):
			a.BooleanAdd(b)
		parts = parts[::2]
	return parts[0]


def copper(board):
	# ドリルはめっき部の内側として結合にのみ使用する。穴径と異ネットの離隔は別途DRC。
	geometry = defaultdict(list)
	centres = defaultdict(list)
	for zone in board.Zones():
		if not zone.GetIsRuleArea():
			for layer in zone.GetLayerSet().Seq():
				p = k.SHAPE_POLY_SET()
				p.Append(zone.GetFilledPolysList(layer))
				require(p.OutlineCount()>0,'Empty pour')
				geometry[layer,zone.GetNetname()].append(p)
	for item in [*board.GetTracks(),*(p for f in board.GetFootprints() for p in f.Pads())]:
		net = item.GetNetname()
		if not net:
			require(not any(item.IsOnLayer(layer) for layer in LAYERS),'Unassigned copper')
			continue
		pad = isinstance(item,k.PAD)
		layers = []
		for layer in LAYERS:
			if not item.IsOnLayer(layer) or (hasattr(item,'FlashLayer') and not item.FlashLayer(layer)):
				continue
			p = k.SHAPE_POLY_SET()
			item.TransformShapeToPolygon(p,layer,0,200,k.ERROR_INSIDE)
			require(p.OutlineCount()==1,'Unexpected copper primitive')
			geometry[layer,net].append(p)
			layers.append(layer)
		require(layers,'Missing copper '+net)
		if pad or isinstance(item,k.PCB_VIA):
			ref = item.GetParentFootprint().GetReference()+'.'+item.GetNumber() if pad else ''
			centres[net].append((ref,item.GetPosition(),layers))
	return {key:union(parts) for key,parts in geometry.items()},centres


def connectivity(shapes,centres,y):
	# クリップ後の銅箔の連結成分にパッドを対応付け、めっき穴で層間をつなぐ。
	clip = rectangle(y)
	endpoints,opens = {},{}
	for net,contacts in centres.items():
		parent = {}
		def root(node):
			while parent.get(node,node)!=node:
				node = parent[node]
			return node
		layers = {}
		for layer in LAYERS:
			if (layer,net) in shapes:
				p = k.SHAPE_POLY_SET()
				p.BooleanIntersection(shapes[layer,net],clip)
				layers[layer] = p
		pads = {}
		for ref,pos,parts in contacts:
			if pos.y>=y:
				continue
			nodes = []
			for layer in parts:
				p = layers[layer]
				hits = [i for i in range(p.OutlineCount()) if p.Contains(pos,i)]
				require(len(hits)==1,'Pad or via centre '+net+' '+ref)
				nodes.append((layer,hits[0]))
			for node in nodes[1:]:
				parent[root(node)] = root(nodes[0])
			if ref:
				require(ref not in pads,'Duplicate terminal '+ref)
				pads[ref] = nodes[0]
		if pads:
			components = defaultdict(set)
			for ref,node in pads.items():
				components[root(node)].add(ref)
			if len(components)>1:
				opens[net] = sorted(components.values(),key=len)[:-1]
			endpoints[net] = set(pads)
	return endpoints,opens


def exposure(shapes,y):
	exposed = []
	for (layer,net),poly in shapes.items():
		for l,r in intervals(poly,y):
			exposed.append((LAYERS.index(layer),l,r,net))
	return sorted(exposed)


def gap(items,y):
	before,after = [],[]
	for item in items:
		box = item.GetBoundingBox()
		if box.GetBottom()<y:
			before.append(y-box.GetBottom())
		elif box.GetTop()>y:
			after.append(box.GetTop()-y)
		else:
			raise ValueError('Cut through pad or via')
	return min(before),min(after)


def clearance(board,exposed):
	lines = [d for d in board.GetDrawings() if d.GetLayerName()=='User.Drawings' and
		isinstance(d,k.PCB_SHAPE)]
	require(len(lines)==1 and lines[0].GetStart()==k.VECTOR2I(LEFT,CUT) and
		lines[0].GetEnd()==k.VECTOR2I(RIGHT,CUT),'Cut marker')
	land,tail = gap((p for f in board.GetFootprints() for p in f.Pads()),CUT)
	via,_ = gap((v for v in board.GetTracks() if isinstance(v,k.PCB_VIA)),CUT)
	# 現行レイアウトは直線のみ。切断線を横断しないネットの配線のうち最も近い銅箔端を調べる。
	tracks = []
	for t in board.GetTracks():
		if isinstance(t,k.PCB_VIA):
			continue
		require(t.GetClass()=='PCB_TRACK','Only straight traces supported')
		d = CUT-max(t.GetStart().y,t.GetEnd().y)-t.GetWidth()//2
		if d>=0 and t.GetNetname() not in exposed:
			tracks.append((d,t.GetNetname()))
	trace,net = min(tracks)
	print(f'Nominal um: nearest trace {net} {trace/UM}, pad {land/UM}, via {via/UM:.2f}, tail pad {tail/UM}')
	require((net,trace,land,tail)==('SE_VCC',165*UM,330*UM,115*UM),'Edge distances')


def report(board):
	shapes,centres = copper(board)
	spans = exposure(shapes,CUT)
	clearance(board,{s[3] for s in spans})
	full,opens = connectivity(shapes,centres,92*MM)
	require(not opens and len(full)==75 and sum(map(len,full.values()))==254,'Full length connectivity')
	# 切断位置をSW1/2のランド直前までずらしても、どちらの分断も解消しない。
	for y in (CUT-100*UM,CUT,CUT+115*UM-1):
		retained,opens = connectivity(shapes,centres,y)
		require(len(retained)==74 and sum(map(len,retained.values()))==236,'Retained contacts')
		require(opens=={'GND':[{'C8.2','C22.2','D2.2'}],'3V3':[{'C9.1','D2.4'}]},'Unexpected split '+str(opens))
		print(f'Y={y/MM:.6f} mm, 236 pads, isolated GND C8.2 C22.2 D2.2 and 3V3 C9.1 D2.4')
	require(len(spans)==20 and {s[3] for s in spans}=={'GND','3V3','5V_SYS','SWDIO','SWCLK','USB_BOOT',
		'RUN','GP11','GP12','GP13','GP14'},'Exposed copper')
	gaps = [b[1]-a[2] for a,b in zip(spans,spans[1:]) if a[0]==b[0] and a[3]!=b[3]]
	require(min(gaps)==110*UM,'Minimum lateral clearance')
	for layer,l,r,net in spans:
		print(board.GetLayerName(LAYERS[layer]),net,f'{float(l-LEFT)/MM:.5f} {float(r-LEFT)/MM:.5f}')
	print('CUT BLOCKED: full-length CAM only, two open supplies, 20 exposed copper intervals')
	return not opens and not spans


if __name__=='__main__':
	parser = argparse.ArgumentParser(description=__doc__)
	parser.add_argument('--require-cut-ready',action='store_true',help='fail when the cut is blocked')
	args = parser.parse_args()
	require(sha256(BOARD.read_bytes()).hexdigest()==SHA,'Review new FG16 layout')
	connected = report(k.LoadBoard(str(BOARD)))
	if args.require_cut_ready and not connected:
		raise SystemExit(1)

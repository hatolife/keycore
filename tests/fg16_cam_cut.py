"""0115/0116。固定した全長版と短縮試案のGerberから独立に切断前後の導通を照合する。"""
import argparse
from collections import defaultdict
from hashlib import sha256
from math import hypot
from pathlib import Path
import re
from zipfile import ZipFile

import numpy as np
from PIL import Image, ImageDraw
from scipy.ndimage import label


CAM = Path(__file__).resolve().parents[1]/'hardware/rp2350ss/16mm/manufacturing/single-cam'
ZIP = 'RP2350SS-FG16-single-J1-fitted-Gerber.zip'
SHA = 'c873b11f77bb0b9151c77e64d131c49643e19febdb4f36d3d2c4604919e70348'


def check(ok,reason):
	if not ok:
		raise ValueError(reason)


def holes(lines,short,regulator):
	found = []
	for line in lines:
		if not line.startswith('X'):
			continue
		# 4個の長穴はG85の始点と終点の中点を使用する。
		points = [(float(x),-float(y)) for x,y in re.findall(r'X([\d.]+)Y(-[\d.]+)',line)]
		check(len(points) in (1,2),'Plated drill')
		found.append(tuple(sum(v)/len(points) for v in zip(*points)))
	check(len(set(found))==len(found)==(142 if regulator else 141 if short else 163),'Unexpected drill count')
	return found


def draw(lines,scale):
	# KiCad 10.0.8〜9の指定した4銅層のみ。正極性、mm、絶対座標、直線と領域。
	check({'%FSLAX46Y46*%','%MOMM*%','%LPD*%','%TF.FilePolarity,Positive*%'}<=set(lines),'Gerber format')
	image = Image.new('L',(17*scale,42*scale))
	canvas = ImageDraw.Draw(image)
	tools = {}
	pads = {}
	region = None
	ref = net = None
	macro = False
	for line in lines:
		if line=='%AMRoundRect*':
			macro = True
		if macro:
			macro = not line.endswith('*%')
			continue
		if m:=re.fullmatch(r'%ADD(\d+)(R|C|O|RoundRect),(.+)\*%',line):
			tools[m[1]] = m[2],[float(v)*scale for v in m[3].split('X')]
		elif m:=re.fullmatch(r'D(\d+)\*',line):
			kind,args = tools[m[1]]
		elif line=='%TD*%':
			ref = net = None
		elif line.startswith('%TO.P,'):
			ref = '.'.join(line[6:-2].split(',')[:2])
		elif line.startswith('%TO.N,'):
			net = line[6:-2]
		elif line=='G36*':
			check(region is None,'Nested region')
			region = []
		elif line=='G37*':
			check(region and region[0]==region[-1],'Open region')
			canvas.polygon(region,fill=1)
			region = None
		elif m:=re.fullmatch(r'X(\d+)Y-(\d+)D0([123])\*',line):
			x,y = (round((int(m[i])/1e6-o)*scale) for i,o in ((1,49),(2,49.5)))
			if region is not None:
				check(m[3]==('1' if region else '2'),'Region path')
				region.append((x,y))
			elif m[3]=='1':
				check(kind=='C','Trace aperture')
				d = round(args[0])
				canvas.line((previous,(x,y)),fill=1,width=d)
				for a,b in (previous,(x,y)):
					canvas.ellipse((a-d//2,b-d//2,a+d//2,b+d//2),fill=1)
			elif m[3]=='3':
				if kind=='RoundRect':
					r = args[0]
					w,h = (max(map(abs,args[i:9:2]))+r for i in (1,2))
					check(args[-1]==0,'Rotated RoundRect')
				else:
					w,h = args[0]/2,args[-1]/2
					r = 0 if kind=='R' else min(w,h)
				canvas.rounded_rectangle((x-w,y-h,x+w,y+h),radius=r,fill=1)
				if ref:
					check(net and ref not in pads,'Duplicate Gerber pad')
					pads[ref] = (net,x,y)
					ref = None
			previous = (x,y)
		else:
			check(line.startswith(('%TF.','%TA.','%TD.','%TO.C,','G04 ','G01*','M02*',
				'%FSLAX46Y46*%','%MOMM*%','%LPD*%')),'Unexpected command '+line)
	return image,pads


def usb_contacts(pads,scale):
	# 部品面・開口が上。J1は図面上の位置を起点に銅箔をたどり、端子名への付替えも検出する。
	order = 'A12B1 A9B4 B5 A8 B6 A7 A6 B7 A5 B8 A4B9 A1B12'.split()
	xs = [54.2,55,55.65,56.15,56.65,57.15,57.65,58.15,58.65,59.15,59.8,60.6]
	expected = {'J1.'+n:(x,57.415) for n,x in zip(order,xs,strict=True)}
	expected.update({'U5.4':(58.49,59.695),'U5.5':(57.54,59.695),'U5.6':(56.59,59.695),
		'R1.1':(62.95,58.1),'R2.1':(55.52,58.58)})
	for name,(x,y) in expected.items():
		check(pads[name][1:]==(round((x-49)*scale),round((y-49.5)*scale)), 'USB position '+name)


def usb_copper(pins,components,root):
	# Gerberに書かれたネット名の一致に加え、4層とめっき穴で復元した島の全端子を照合する。
	def connected(ref):
		return components[root(pins[ref][1])]
	for name,group in (('USB_D_P','J1.A6 J1.B6 U5.6'),('USB_D_N','J1.A7 J1.B7 U5.4'),
			('CC1','J1.A5 R1.1'),('CC2','J1.B5 R2.1'),('USB_DP','U1.52 R3.2'),('USB_DM','U1.51 R4.2'),
			('ESD_P','U5.1 R3.1'),('ESD_N','U5.3 R4.1'),
			('USB_VBUS','J1.A4B9 J1.A9B4 C3.1 D1.2 U5.5 R9.1')):
		refs = set(group.split())
		check(all(pins[r][0]==name and connected(r)==refs for r in refs),'USB copper '+name)
	for ref in ('J1.A8','J1.B8'):
		check(connected(ref)=={ref} and pins[ref][0].startswith('unconnected-'),'SBU connected '+ref)
	check({'J1.A1B12','J1.A12B1','J1.SH1','J1.SH2','J1.SH3','J1.SH4','U5.2','R1.2','R2.2'}<=connected('U1.61'),
		'USB return')


def inspect(data,scale,*,short=False,regulator=False,usb=False):
	levels = (83.13,) if short else (90.78,83.13)
	drills = [(round((x-49)*scale),round((y-49.5)*scale)) for x,y in holes(data('-PTH.drl'),short,regulator)]
	pins = defaultdict(dict)
	contacts = defaultdict(lambda:defaultdict(set))
	for layer in ('.gtl','.g1','.g2','.gbl'):
		image,pads = draw(data(layer),scale)
		if usb and layer=='.gtl':
			usb_contacts(pads,scale)
		for level in levels:
			limit = round((level-49.5)*scale)
			# 銅箔の4近傍だけを結合する。ネット属性は導通の判定後に端子の分類へ使う。
			regions,_ = label(np.asarray(image)[:limit])
			for x,y in drills:
				if y<limit:
					check(regions[y,x]!=0,'No annulus at hole centre')
					contacts[level][x,y].add((layer,int(regions[y,x])))
			if short:
				check(not np.any(np.asarray(image)[limit:]),'Copper beyond short outline')
			if layer=='.gtl':
				check(len(pads)==(232 if short else 254),'Front pads')
			for ref,(net,x,y) in pads.items():
				if y>=limit:
					continue
				check(regions[y,x]!=0,'Empty pad')
				node = layer,int(regions[y,x])
				if ref in pins[level]:
					check(pins[level][ref][0]==net and node in contacts[level][x,y],'PTH inconsistency')
				elif layer=='.gtl' or (short and layer=='.gbl' and ref.startswith('TP')):
					pins[level][ref] = (net,node)
				else:
					raise ValueError('Unexpected pad '+ref)
			del regions
	for level in levels:
		parent = {}
		def root(node):
			while node in parent:
				node = parent[node]
			return node
		for nodes in contacts[level].values():
			check(len(nodes)==4,'Missing inner annulus')
			a,*others = nodes
			for node in others:
				if root(node)!=root(a):
					parent[root(node)] = root(a)
		nets,components = defaultdict(set),defaultdict(set)
		for ref,(net,node) in pins[level].items():
			nets[net].add(root(node))
			components[root(node)].add(ref)
		check(len(set().union(*nets.values()))==sum(map(len,nets.values())),'Short between nets')
		if usb:
			usb_copper(pins[level],components,root)
			print('J1 positions, two Rd paths, SBU isolation, VBUS, ground and USB data copper OK')
		broken = [sorted(components[c]) for net,nodes in nets.items() if len(nodes)>1
			for c in sorted(nodes,key=lambda c:len(components[c]))[:-1]]
		print('Gerber',1000/scale,'um/pixel',level,'mm',len(pins[level]),'pads',sorted(broken))
		check(sorted(broken)==([['C22.2','C8.2','D2.2'],['C9.1','D2.4']] if not short and level==83.13 else []),
			'Unexpected connected components')


		check(len(pins[level])==(236 if level==83.13 else 254),'Missing Gerber terminals')
		if short:
			for ref,net in {'TP1.1':'SWCLK','TP2.1':'SWDIO','TP7.1':'RUN','TP8.1':'USB_BOOT'}.items():
				check(pins[level][ref][0]==net,'Back-side recovery contact')


def openings(lines):
	# マスクは負極性ファイル中の開口、ペーストは正極性。いずれも指定版はフラッシュだけ。
	tools = {}
	ref = None
	check('%LPD*%' in lines and '%LPC*%' not in lines and 'G36*' not in lines,'Expected flashes only')
	for line in lines:
		if m:=re.fullmatch(r'%ADD(\d+)(R|O|RoundRect),(.+)\*%',line):
			args = [float(s) for s in m[3].split('X')]
			if m[2]=='RoundRect':
				check(args[-1]==0,'Rotated aperture')
				r = args[0]
				w,h = (max(map(abs,args[i:9:2]))+r for i in (1,2))
			else:
				w,h = (v/2 for v in args)
				r = 0 if m[2]=='R' else min(w,h)
			tools[m[1]] = w,h,r
		elif m:=re.fullmatch(r'D(\d+)\*',line):
			shape = tools[m[1]]
		elif line.startswith('%TO.C,'):
			ref = line[6:-2]
		elif line=='%TD*%':
			ref = None
		elif line.startswith('X'):
			m = re.fullmatch(r'X(\d+)Y-(\d+)D03\*',line)
			check(m and ref,'Unrecognised opening')
			yield ref,int(m[1])/1e6,int(m[2])/1e6,*shape


def clearance(data,regulator):
	drill = data('-PTH.drl')
	check('T1C0.200' in drill,'Via diameter')
	vias = [tuple(map(float,m.groups())) for line in drill[drill.index('T1')+1:drill.index('T3')]
		if (m:=re.fullmatch(r'X([\d.]+)Y-([\d.]+)',line))]
	check(len(vias)==(112 if regulator else 111),'Via count')
	for suffix,expected in (('.gts',232),('.gbs',34),('.gtp',211)):
		lines = data(suffix)
		sign = 'Positive' if suffix=='.gtp' else 'Negative'
		check(f'%TF.FilePolarity,{sign}*%' in lines,'Polarity')
		aps = list(openings(lines))
		check(len(aps)==expected,'Unexpected mask or paste openings')
		results = []
		for ref,x,y,w,h,r in aps:
			for a,b in vias:
				gap = hypot(max(0,abs(x-a)-w+r),max(0,abs(y-b)-h+r))-r-.1
				results.append((gap,ref,x,y,a,b))
		gap,ref,x,y,a,b = min(results)
		print(f'{suffix} {expected} apertures, min drill gap {gap:.6f} mm at {ref} ({x}, {y}) via ({a}, {b})')
		check(gap>=.100-1e-9,'Short layout drill margin regression')
		if suffix=='.gtp':
			check(sum(ref=='D2' for ref,*_ in aps)==4,'Raw paste must include D2')
			for ref in ('C18','U3'):
				print(ref,'minimum paste gap',round(min(g for g,name,*_ in results if name==ref),6))


def main():
	parser = argparse.ArgumentParser(description=__doc__)
	opts = parser.add_mutually_exclusive_group()
	opts.add_argument('--usb',type=Path,help='33.13 mm with FG drawing land order')
	opts.add_argument('--regulator',type=Path,help='33.13 mm with revised regulator')
	opts.add_argument('--short',type=Path,help='temporary KiCad exports of the 33.13 mm evaluation only')
	args = parser.parse_args()
	if args.short or args.regulator or args.usb:
		regulator = bool(args.regulator or args.usb)
		def generated(suffix):
			stem = 'fg16-33-usb' if args.usb else 'fg16-33-regulator' if regulator else 'fg16-33-evaluation'
			name, = (args.short or args.regulator or args.usb).glob(stem+'*'+suffix)
			return name.read_text('ascii').splitlines()
		clearance(generated,regulator)
		for scale in (100,200):
			inspect(generated,scale,short=True,regulator=regulator,usb=bool(args.usb))
		return
	check(sha256((CAM/ZIP).read_bytes()).hexdigest()==SHA,'Recheck CAM source')
	with ZipFile(CAM/ZIP) as archive, ZipFile(CAM/'led-fitted'/ZIP.replace('-Gerber','-D2-fitted-Gerber')) as led:
		for name in archive.namelist():
			if name.endswith(('.gtl','.g1','.g2','.gbl','-PTH.drl')):
				check(archive.read(name)==led.read(name),'D2 copper or drill differs')
		def full(suffix):
			name, = [n for n in archive.namelist() if n.endswith(suffix)]
			return archive.read(name).decode('ascii').splitlines()
		for scale in (100,200):
			inspect(full,scale)


if __name__=='__main__':
	main()

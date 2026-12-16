from pathlib import Path
import sys,json
import cadquery as cq
import numpy as np
import trimesh
P=Path(__file__).resolve().parent
SRC=P/'source' if (P/'source').exists() else P.parent/'ss44_mechanical'
sys.path.insert(0,str(SRC))
import model as m
m.OUT=P
m.BOTTOM_TOP=-4.6
m.DESK=-6.6
m.COL["fastener"]=(.64,.65,.68)
m.COL["spacer"]=(.70,.52,.20)
keys,caps,hull,rear,off=m.layout(15)
parts,_=m.build(15,'B')
orig={n:(s,c) for n,s,c in parts}
top=m.solidpoly(hull,3.5,1.5)
orig['top_plate']=(top.cut(*[m.B(0,0,3.4,14,14,1.7).rotate((0,0,0),(0,0,1),a).translate((x,y,0)) for x,y,a in keys]),'plate')
# モジュールの長手軸まわりに180度回し、USB側は維持する。
module_names=['module_PCB','USB_shell','USB_tongue','U1','U2','U3','U4','U5','L1','X1','SW1','SW2']+[n for n in orig if n.startswith('USB_tab_')]
for d,z in [(orig,1.)]:
 for n in module_names:
  s,c=d[n];d[n]=(s.rotate((0,0,z),(0,1,z),180),c)
 s,c=d['USB_plug_overmold'];d['USB_plug_overmold']=(s.translate((0,0,-1.64)),c)
 # ボタン操作穴は設けない。
 d['bottom_plate']=(m.solidpoly(hull,m.BOTTOM_TOP-m.BOTTOM_T,m.BOTTOM_T),'bottom')
# 下面の部品を通すための開口を11 mmへ拡幅し、ピン列は維持する。
orig['carrier']=(orig['carrier'][0].cut(m.B(0,rear+20.34,-1.7,11,41.1,1.8)),'carrier')
# 9点固定。上下のスペーサーは別々に締結し、下板だけを外せる構成。
from shapely.geometry import Point,box
import math
sites=[(s*x,y) for x,y in [(14,-29),(92,-28),(96,26),(8,36)] for s in (-1,1)]+[(0,60)]
assert all(hull.buffer(-2.6).covers(Point(x,y)) and min(p.distance(Point(x,y)) for p in caps)>2.6 and box(-8,rear,8,rear+40.78).distance(Point(x,y))>2.6 for x,y in sites)
for n,z,h in [('carrier',-1.6,1.6),('top_plate',3.5,1.5),('bottom_plate',-5.6,1.0)]:
 s,c=orig[n];orig[n]=(s.cut(*[m.cyl(x,y,z-.05,1.1,h+.1) for x,y in sites]),c)
def hexbody(x,y,z,h,depth=None):
 if depth is None:depth=h+.02
 return cq.Workplane('XY').workplane(offset=z).center(x,y).polygon(6,4/math.cos(math.pi/6)).extrude(h).val().cut(m.cyl(x,y,z-.01,1,depth+.01))
upper=[];lower=[];top_screws=[];bottom_screws=[];male=[]
for x,y in sites:
 upper.append(hexbody(x,y,0,3.5));lower.append(hexbody(x,y,-4.6,3.0,2.4))
 male.append(m.cyl(x,y,-1.6,1,3.0))
 top_screws.extend([m.cyl(x,y,2,1,3),m.cyl(x,y,5,2,.5)])
 bottom_screws.extend([m.cyl(x,y,-5.6,1,3),m.cyl(x,y,-6.1,2,.5)])
for n,parts,c in [('upper_spacers',upper,'spacer'),('lower_spacers',lower,'spacer'),('lower_male_threads',male,'spacer'),('top_screws',top_screws,'fastener'),('bottom_screws',bottom_screws,'fastener')]:orig[n]=(m.compound(parts),c)
# ゴム足を下板に追従させ、ねじ頭と接触しない配置にする。
feet=[]
for x,y in [(-85,-26),(85,-26),(-88,25),(88,25),(-13,47),(13,47)]:
 if hull.buffer(-3.5).covers(Point(x,y)) and min(math.hypot(x-a,y-b) for a,b in sites)>5.5:feet.append(m.cyl(x,y,-6.6,3.5,1))
assert len(feet)>=4,len(feet)
print('feet:',len(feet),flush=True)
orig['feet']=(m.compound(feet),'foot')
(P/'mounting.csv').write_text('id,x_mm,y_mm,hole_diameter_mm\n'+''.join(f'H{i},{x},{y},2.2\n' for i,(x,y) in enumerate(sites,1)))

checks=[];rows=[]
pairs=set(tuple(sorted((n,k))) for n in module_names for k in ('carrier','top_plate','bottom_plate','MX_switch','MX_pin','MX_upper','MX_stem','header_pins'))
pairs.update(tuple(sorted((n,k))) for n,k in [('USB_plug_overmold',p) for p in ('carrier','top_plate','bottom_plate','feet')]+[('header_pins',p) for p in ('carrier','top_plate','bottom_plate','MX_switch','MX_pin','MX_upper','MX_stem')]+[('bottom_plate','MX_pin'),('carrier','MX_switch'),('carrier','MX_pin'),('top_plate','MX_switch'),('top_plate','MX_upper')])
# 下板と全ての部品についても確認する。
pairs.update(tuple(sorted(('bottom_plate',n))) for n in orig if n!='bottom_plate')
fasteners=['upper_spacers','lower_spacers','lower_male_threads','top_screws','bottom_screws']
for n in fasteners:
 for k in orig:
  if n!=k:pairs.add(tuple(sorted((n,k))))
for label,d in [('overlap',orig)]:
 for n,k in sorted(pairs):
  s,t=d[n][0],d[k][0];a,b=s.BoundingBox(),t.BoundingBox()
  if min(a.xmax,b.xmax)-max(a.xmin,b.xmin)<=1e-7 or min(a.ymax,b.ymax)-max(a.ymin,b.ymin)<=1e-7 or min(a.zmax,b.zmax)-max(a.zmin,b.zmin)<=1e-7:v=0.
  else:v=s.intersect(t).Volume()
  checks.append(dict(variant=label,part1=n,part2=k,intersection_mm3=round(v,8)))
 bad=[r for r in checks if r['variant']==label and r['intersection_mm3']>1e-6];print(label,'collisions',bad,flush=True)
 b=d['USB_shell'][0].BoundingBox();axis=(b.zmin+b.zmax)/2
 sw=min(d[n][0].BoundingBox().zmin for n in ('SW1','SW2'))
 rows.append(dict(variant=label,module_zmin=round(d['module_PCB'][0].BoundingBox().zmin,3),module_zmax=round(d['module_PCB'][0].BoundingBox().zmax,3),usb_axis=round(axis,3),usb_center_from_desk=round(axis-m.DESK,3),plug6_5_gap=round(axis-m.DESK-3.25,3),plug8_gap=round(axis-m.DESK-4,3),plug10_gap=round(axis-m.DESK-5,3),button_tip_z=round(sw,3),button_to_bottom_inner_plane=round(sw-m.BOTTOM_TOP,3),usb_to_top_inner_plane=round(3.5-b.zmax,3),usb_to_bottom_inner_plane=round(b.zmin-m.BOTTOM_TOP,3),collisions=len(bad)))
 print(rows[-1],flush=True)
(P/'checks.json').write_text(json.dumps(checks,indent=2))
import csv
with (P/'comparison.csv').open('w') as f:
 w=csv.DictWriter(f,fieldnames=rows[0]);w.writeheader();w.writerows(rows)
def meshes(d,omit=()):
 result=[]; tris=[]
 for n,(s,c) in d.items():
  if n in omit:continue
  vs,fs=s.tessellate(*((.10,.2) if "--high-resolution" in sys.argv else (.15,.6)))
  v=np.array([q.toTuple() for q in vs]); f=np.array(fs)
  result.append(trimesh.Trimesh(vertices=v,faces=f,process=True));tris.append((v[f],m.COL[c]))
 return result,tris
for label,d in [('overlap',orig)]:
 for suffix,omit in [('assembly',('USB_plug_overmold',)),('bottom_open',('bottom_plate','feet','USB_plug_overmold','bottom_screws'))]:
  mm,tri=meshes(d,omit);mesh=trimesh.util.concatenate(mm);fn=P/f'{label}_{suffix}.stl';mesh.export(fn)
  print(fn.name,fn.stat().st_size,mesh.bounds.tolist(),flush=True)
  m.render(tri,f'{label}_{suffix}',-45,-105)
  if suffix=='assembly':m.render(tri,'top_view',90,90)
  if suffix=='bottom_open':m.render(tri,'bottom_open_detail',-45,-105,((-25,25),(-22,22)))
 _,tri=meshes(d);m.render(tri,f'{label}_detail',0,-90,((-22,22),(-7,7)))
 for n in ('carrier','top_plate','bottom_plate','upper_spacers','lower_spacers','top_screws','bottom_screws'):
  mm,_=meshes({n:d[n]}); mm[0].export(P/f'{label}_{n}.stl')

import cadquery as cq
from shapely.geometry import Polygon, box as sb, MultiPoint
from shapely.ops import unary_union
from shapely import affinity
import math, json, csv, pathlib
import numpy as np
import trimesh
from matplotlib import pyplot as plt
from matplotlib.collections import PolyCollection
OUT=pathlib.Path(__file__).parent
# Units: mm. Y increases toward operator. Z=0 at carrier top.
T=1.6; GAP=.2; PLATE=1.5; PLATE_TOP=5.; BOTTOM_TOP=-4.3; BOTTOM_T=1.; FOOT=1.; DESK=BOTTOM_TOP-BOTTOM_T-FOOT
KEYS=[(16.5,4.125),(33,0),(49.5,0),(66,0),(82.5,0),(99,8.25),(16.5,20.625),(33,16.5),(49.5,16.5),(66,16.5),(82.5,16.5),(99,24.75),(16.5,37.125),(33,33),(49.5,33),(66,33),(82.5,33),(99,41.25),(0,57.75),(16.5,53.625),(33,49.5),(49.5,49.5)]
COL={'carrier':(.13,.37,.29),'plate':(.23,.25,.28),'bottom':(.22,.24,.26),'module':(.12,.47,.34),'shell':(.76,.79,.81),'chip':(.13,.14,.16),'pin':(.78,.60,.24),'switch':(.83,.77,.55),'upper':(.78,.81,.79),'stem':(.68,.44,.24),'plug':(.31,.34,.38),'foot':(.12,.13,.14)}
def B(x,y,z,w,l,h):return cq.Solid.makeBox(w,l,h,cq.Vector(x-w/2,y-l/2,z))
def cyl(x,y,z,r,h):return cq.Solid.makeCylinder(r,h,cq.Vector(x,y,z))
def compound(shapes):return cq.Compound.makeCompound(shapes)
def solidpoly(p,z,h):
 w=cq.Workplane('XY').workplane(offset=z).polyline(list(p.exterior.coords)[:-1]).close()
 for ring in p.interiors:w=w.polyline(list(ring.coords)[:-1]).close()
 return w.extrude(h).val()
def rect_at(x,y,w,l,a):return affinity.rotate(sb(x-w/2,y-l/2,x+w/2,y+l/2),a,origin=(x,y))
def layout(a):
 r=math.radians(a); c,s=math.cos(r),math.sin(r)
 raw=[(x*c+y*s,-x*s+y*c) for x,y in KEYS]
 # ensure >= 1.0 mm gap between mirrored 16 mm keycaps by axis separation.
 off=max(.5-min(x-8*(c+s) for x,y in raw),0)
 # Keep cap envelopes 1 mm away from the module.
 rear0=min(rect_at(x,y,16,16,-a).bounds[1] for x,y in raw)-2
 mod=sb(-8,rear0,8,rear0+40.78)
 while min(rect_at(x+off,y,16,16,-a).distance(mod) for x,y in raw)<1.0:off+=.05
 right=[(x+off,y,-a) for x,y in raw]; left=[(-x,y,a) for x,y,_ in right]
 keys=right+left
 caps=[rect_at(x,y,16,16,ang) for x,y,ang in keys]
 # straight rear edge; outline follows convex hull of each hand, front center relieved.
 rear=min(p.bounds[1] for p in caps)-2
 hull=unary_union(caps).convex_hull.buffer(2,join_style=2)
 # clip rear to actual horizontal datum and use rounded outside corners.
 rear=hull.bounds[1]; hull=hull.union(sb(-16,rear,16,rear+42.5)).convex_hull
 # flat back to accept recessed connector; keep whole geometry inside.
 front=min(max(p.bounds[3] for p in caps[:22]),max(p.bounds[3] for p in caps[22:]))
 # remove excess at front center only if no cap overlap.
 cut=sb(-9,front-5,9,front+5)
 if all(p.distance(cut)>=1.7 for p in caps):hull=hull.difference(cut)
 return keys,caps,hull,rear,off

def switch_parts(x,y,a):
 def move(s):return s.rotate((0,0,0),(0,0,1),a).translate((x,y,0))
 lower=B(0,0,0,13.8,13.8,5)
 flange=B(0,0,5,15.6,15.6,.65)
 top=cq.Workplane('XY').workplane(offset=5.65).rect(14.6,14.6).workplane(offset=5.95).rect(10.6,10.6).loft().val()
 # stem top is 15.2 above PCB (11.6 + 3.6)
 stem=B(0,0,11.6,7,7,3.6)
 # approximate stem cross (external geometry sufficient for stack)
 pin=[B(-3.81,2.54,-3.3,.65,.35,3.3),B(2.54,5.08,-3.3,.65,.35,3.3)]
 pegs=[cyl(0,0,-3.0,1.9,3),cyl(-5.08,0,-2.0,.8,2),cyl(5.08,0,-2.0,.8,2)]
 return [(move(lower),'switch'),(move(flange),'switch'),(move(top),'upper'),(move(stem),'stem')]+[(move(p),'pin') for p in pin]+[(move(p),'switch') for p in pegs]

def module_parts(rear,mz):
 # mz = component-side surface. Module outline exact nominal incl. 9.2x6.5 notch and R.4 relief.
 p=Polygon([(-8,rear),(-4.6,rear),(-4.6,rear+6.5)]+[(-4.2+.4*math.cos(math.pi-i*math.pi/12),rear+6.5+.4*math.sin(math.pi-i*math.pi/12)) for i in range(1,13)]+[(3.8,rear+6.5)]+[(4.2+.4*math.cos(math.pi-i*math.pi/12),rear+6.5+.4*math.sin(math.pi-i*math.pi/12)) for i in range(1,13)]+[(4.6,rear),(8,rear),(8,rear+40.78),(-8,rear+40.78)])
 mod=solidpoly(p,mz-T,T)
 holes=[cyl(x,rear+1.38+i*2.54,mz-T-.01,.5,T+.02) for x in (-7,7) for i in range(16)]
 mod=mod.cut(*holes)
 # shell axis at mz+.02, 8.94 wide by 6.5 long, upper/lower +/-1.64/1.60
 shell=B(0,rear+3.25,mz-1.6,8.94,6.5,3.24)
 try:shell=cq.Workplane(obj=shell).edges('|Y').fillet(1.25).val()
 except:pass
 hole=B(0,rear+2.8,mz+.02-1.28,8.34,5.8,2.56)
 try:hole=cq.Workplane(obj=hole).edges('|Y').fillet(1.0).val()
 except:pass
 shell=shell.cut(hole)
 tongue=B(0,rear+3.4,mz-.35,6.4,5.2,.7)
 # actual footprint placement relative to 57.4,50. Heights are package envelopes, not vendor solids.
 chips=[('U1',0,23.65,7,7,.9,0),('U2',-2.51,16.32,6,5,.8,90),('U3',2.9,30.82,3,3,1,180),('U4',3.48,10.68,2.9,1.6,1.45,90),('U5',.14,10.745,2.9,1.6,1.45,90),('L1',2.85,16.69,2,1.6,1.05,90),('X1',-1.86,30.32,3.2,2.5,.9,90),('SW1',-2.68,36.02,3,4,2,90),('SW2',2.68,36.02,3,4,2,90)]
 parts=[('module_PCB',mod,'module'),('USB_shell',shell,'shell'),('USB_tongue',tongue,'chip')]
 for n,x,y,w,l,h,a in chips:
  p=B(0,0,mz,w,l,h).rotate((0,0,0),(0,0,1),a).translate((x,rear+y,0));parts.append((n,p,'chip' if not n.startswith('SW') else 'shell'))
 # mounting tabs envelopes on actual slot centers; approximate depth including solder
 for x in (-5.625,5.625):
  for y in (2.1,6.1):parts.append((f'USB_tab_{x}_{y}',B(x,rear+y,mz-1.9,.6,1.4,2.2),'shell'))
 return parts

def calc(a,case):
 keys,caps,hull,rear,off=layout(a)
 mz=T+GAP if case=='B' else -T-GAP
 mod=sb(-8,rear,8,rear+40.78)
 min_key=min(p.distance(mod) for p in caps)
 # vertical clearances to nearest solid surfaces; cable overmold external to plate (rear datum).
 axis=mz+.02
 return dict(angle=a,case=case,width=hull.bounds[2]-hull.bounds[0],depth=hull.bounds[3]-hull.bounds[1],area=hull.area/100,cap_module_clearance=min_key,module_top=mz,usb_axis=axis,desk_clearance_6_5=axis-3.25-DESK,desk_clearance_8=axis-4-DESK,switch_pin_bottom_gap=-3.3-BOTTOM_TOP,USB_shell_bottom_gap=mz-1.6-BOTTOM_TOP,button_top_gap=PLATE_TOP-PLATE-(mz+2),module_bottom_gap=mz-T-BOTTOM_TOP,offset=off)

def build(a,case):
 keys,caps,hull,rear,off=layout(a); mz=T+GAP if case=='B' else -T-GAP
 # narrow central window with side rails, open rear; local tab reliefs. carrier pins align with module.
 slot=sb(-5,rear-.1,5,rear+40.98)
 carrierpoly=hull.difference(slot)
 carrier=solidpoly(carrierpoly,-T,T)
 top=solidpoly(hull,PLATE_TOP-PLATE,PLATE)
 bottom=solidpoly(hull,BOTTOM_TOP-BOTTOM_T,BOTTOM_T)
 # All switch footprint holes and plate openings.
 h=[]; openings=[]
 for x,y,ang in keys:
  for px,py,r in [(0,0,2.05),(-5.08,0,.9),(5.08,0,.9),(-3.81,2.54,.75),(2.54,5.08,.75)]:
   rad=math.radians(ang); h.append(cyl(x+px*math.cos(rad)-py*math.sin(rad),y+px*math.sin(rad)+py*math.cos(rad),-T-.1,r,T+.2))
  openings.append(B(0,0,PLATE_TOP-PLATE-.1,14,14,PLATE+.2).rotate((0,0,0),(0,0,1),ang).translate((x,y,0)))
 for x in (-7,7):
  for i in range(16):h.append(cyl(x,rear+1.38+i*2.54,-T-.1,.5,T+.2))
 for x in (-5.625,5.625):
  for y in (2.1,6.1):h.append(B(math.copysign(5.45,x),rear+y,-T-.1,1.2,2.2,T+.2))
 carrier=carrier.cut(*h);top=top.cut(*openings)
 # B: through cutouts for BOOTSEL/RESET and rear USB shell tolerance. No pocket milling.
 if case=='B':
  for x in (-2.68,2.68):top=top.cut(B(x,rear+36.02,3.49,5,5,1.6))
  top=top.cut(B(0,rear+3.45,3.49,10.0,7.1,1.6))
 parts=[('carrier',carrier,'carrier'),('top_plate',top,'plate'),('bottom_plate',bottom,'bottom')]+module_parts(rear,mz)
 swgroups={}
 for x,y,ang in keys:
  for p,c in switch_parts(x,y,ang):swgroups.setdefault(c,[]).append(p)
 for c,p in swgroups.items():parts.append(('MX_'+c,compound(p),c))
 # bare short 0.64mm pins, no plastic spacer; trim top and bottom protrusion.
 pins=[]
 for x in (-7,7):
  for i in range(16):pins.append(B(x,rear+1.38+i*2.54,min(-T,mz-T)-.45,.64,.64,max(0,mz)-min(-T,mz-T)+.9))
 parts.append(('header_pins',compound(pins),'pin'))
 # plug body outside rear plane. 6.5 x 12.35 envelope, 18mm body depth assumed.
 axis=mz+.02; plug=B(0,rear-9-.1,axis-3.25,12.35,18,6.5)
 parts.append(('USB_plug_overmold',plug,'plug'))
 # feet located on lower plate, modeled by simple boxes.
 feet=[]
 for x in (-72,72):
  for y in (rear+22,rear+49):
   if hull.contains(sb(x-5,y-4,x+5,y+4)):feet.append(B(x,y,DESK,10,8,FOOT))
 if feet:parts.append(('feet',compound(feet),'foot'))
 # exact boolean interference for selected pair groups (intentional joints excluded).
 d={n:s for n,s,c in parts}; check=[]
 tests=[('carrier','module_PCB'),('carrier','USB_shell'),('top_plate','USB_shell'),('bottom_plate','USB_shell'),('bottom_plate','module_PCB'),('top_plate','SW1'),('top_plate','SW2'),('top_plate','header_pins'),('bottom_plate','header_pins'),('carrier','MX_pin'),('bottom_plate','MX_pin'),('top_plate','MX_switch'),('top_plate','MX_upper'),('carrier','USB_plug_overmold'),('top_plate','USB_plug_overmold'),('bottom_plate','USB_plug_overmold'),('module_PCB','MX_switch'),('USB_shell','MX_switch'),('carrier','header_pins'),('carrier','MX_switch'),('module_PCB','header_pins')]+[('carrier',n) for n in d if n.startswith('USB_tab_')]
 for n,m in tests:
  try:vol=d[n].intersect(d[m]).Volume()
  except Exception:vol=None
  check.append({'part1':n,'part2':m,'intersection_mm3':vol})
 return parts,check

def save(parts,name):
 ass=cq.Assembly(name=name);scene=trimesh.Scene(); tris=[]
 for n,s,c in parts:
  rgb=COL[c];ass.add(s,name=n,color=cq.Color(*rgb));vs,fs=s.tessellate(.15,.2);verts=np.array([v.toTuple() for v in vs]); faces=np.array(fs)
  mesh=trimesh.Trimesh(vertices=verts,faces=faces,process=False);mesh.visual.face_colors=[int(i*255) for i in rgb]+[255];scene.add_geometry(mesh,node_name=n,geom_name=n);tris.append((verts[faces],rgb))
 ass.save(str(OUT/(name+'.step')));scene.export(str(OUT/(name+'.glb')))
 return tris

def render(tris,name,elev=26,az=-110,zoom=None):
 # orthographic painter's render from actual tessellated CAD, not hand-drawn.
 e,a=math.radians(elev),math.radians(az); view=np.array([math.cos(e)*math.cos(a),math.cos(e)*math.sin(a),math.sin(e)]);right=np.array([-math.sin(a),math.cos(a),0]);up=np.cross(view,right)
 points=[];cols=[];depth=[]
 light=np.array([-.4,-.5,.76]);light/=np.linalg.norm(light)
 for tr,rgb in tris:
  normal=np.cross(tr[:,1]-tr[:,0],tr[:,2]-tr[:,0]);norm=np.linalg.norm(normal,axis=1);normal=normal/np.maximum(norm[:,None],1e-12)
  shade=.55+.45*np.maximum(0,normal@light); colors=np.array(rgb)[None,:]*shade[:,None]; mask=(normal@view)>-1e-6
  tr=tr[mask];points.extend(np.stack([tr@right,tr@up],axis=-1));cols.extend(colors[mask]);depth.extend((tr@view).mean(axis=1))
 order=np.argsort(depth);pts=np.array(points)[order]; colors=np.array(cols)[order];fig,ax=plt.subplots(figsize=(12,5.5),dpi=170);fig.patch.set_facecolor('#f5f6f8');ax.set_facecolor('#f5f6f8');ax.add_collection(PolyCollection(pts,facecolors=colors,edgecolors='none'));ax.autoscale();ax.set_aspect('equal');
 if zoom is not None:ax.set_xlim(*zoom[0]);ax.set_ylim(*zoom[1]);
 ax.axis('off');fig.tight_layout();fig.savefig(OUT/(name+'.png'),bbox_inches='tight',pad_inches=.12);plt.close(fig)

if __name__=='__main__':
 rows=[calc(a,c) for a in (10,12.5,15,18,20) for c in ('A','B')]
 with open(OUT/'comparison.csv','w') as f:w=csv.DictWriter(f,fieldnames=rows[0]);w.writeheader();w.writerows(rows)
 print(json.dumps(rows,indent=1),flush=True)
 for case in ('A','B'):
  parts,check=build(15,case); print(case,check,flush=True);(OUT/f'checks_{case}.json').write_text(json.dumps(check,indent=2))
  tris=save(parts,'assembly_'+case);render(tris,'assembly_'+case);render(tris,'front_'+case,0,-90);render(tris,'detail_'+case,0,-90,((-23,23),(-8,17)))
  if case=='B':
   no_top=[p for p in parts if p[0]!='top_plate']; render(save(no_top,'assembly_B_open'),'assembly_B_open',45,-105)
   sw=switch_parts(0,0,0);save([(f'MX_{i}',p,c) for i,(p,c) in enumerate(sw)],'Cherry_MX')
   save(module_parts(0,0),'rp2350ss_FG16')

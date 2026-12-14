#!/usr/bin/env python3
"""Verify frozen source artwork, panel drill and assembly tables (stdlib only)."""
import csv,math,re,sys,zipfile
from collections import Counter
from decimal import Decimal as D
from pathlib import Path
source,out=map(Path,sys.argv[1:3])
def art(s):
    body=s.split('G04 APERTURE END LIST*\n',1)[1]
    coords=re.findall(r'^X(-?\d+)Y(-?\d+)((?:I-?\d+J-?\d+)?D0[123])\*$',body,re.M)
    return [(int(x),int(y),k) for x,y,k in coords]
def csvp(p): return list(csv.DictReader(p.open(encoding='utf-8-sig')))
def nc(s):
    tool=None; res=[]
    for line in s.splitlines():
        if re.fullmatch(r'T\d+',line): tool=line
        if line.startswith('X'):
            co=tuple((D(x),D(y)) for x,y in re.findall(r'X(-?[\d.]+)Y(-?[\d.]+)',line))
            assert len(co)==1 or len(co)==2 and 'G85' in line
            res.append((tool,co))
    return res
def get(z,ext): return z.read(next(k for k in z.namelist() if k.endswith(ext))).decode()
def sp(ext): return next((source/'gerbers').glob('*'+ext)).read_text()
frozen=nc(sp('-PTH.drl'))
assert Counter((tool,len(xy)) for tool,xy in frozen)=={('T1',1):128,('T3',1):32,('T2',2):4}
def outline(s):
    body=s.split('G04 APERTURE END LIST*\n',1)[1]
    arcs=[]; loops=[]; pts=[]; mode=1
    for line in body.splitlines():
        if line in ('G01*','G03*'): mode=int(line[2]);continue
        if not (m:=re.fullmatch(r'X(-?\d+)Y(-?\d+)(?:I(-?\d+)J(-?\d+))?D0([12])\*',line)): continue
        x,y=map(int,m.group(1,2))
        if m[5]=='2':
            if pts:
                assert pts[0]==pts[-1]; loops.append(pts)
            pts=[(x,y)]
        elif mode==3:
            xa,ya=pts[-1]; cx=xa+int(m[3]); cy=ya+int(m[4]); assert (xa,ya)==(cx-400000,cy) and (x,y)==(cx+400000,cy)
            arcs.append((cx,cy))
            for j in range(1,17):
                a=math.pi*(1+j/16); pts.append((round(cx+400000*math.cos(a)),round(cy+400000*math.sin(a))))
        else:
            pts.append((x,y))
    assert pts[0]==pts[-1]; loops.append(pts)
    return loops,arcs
def orient(a,b,c): return (b[0]-a[0])*(c[1]-a[1])-(b[1]-a[1])*(c[0]-a[0])
def intersects(a,b,c,d):
    if any(max(min(a[i],b[i]),min(c[i],d[i]))>min(max(a[i],b[i]),max(c[i],d[i])) for i in range(2)): return False
    return orient(a,b,c)*orient(a,b,d)<=0 and orient(c,d,a)*orient(c,d,b)<=0
def inside(pt,poly):
    x,y=pt; c=False
    for a,b in zip(poly,poly[1:]):
        ax,ay=a; bx,by=b
        if (ay>y)!=(by>y) and x<(bx-ax)*(y-ay)/(by-ay)+ax:c=not c
    return c
for n in range(1,5):
    p=out/f'{n}up'; arrays=[]
    for fitted in (True,False):
        q=p/('J1-fitted' if fitted else 'J1-omitted')
        with zipfile.ZipFile(next(q.glob('*Gerber.zip'))) as z, zipfile.ZipFile(next(q.glob('*Stencil.zip'))) as st:
            assert z.testzip() is None and st.testzip() is None
            layers={k.split('-',4)[-1].split('-',2)[-1]:z.read(k) for k in z.namelist() if not k.endswith('.gtp')}
            assert len(layers)==11
            arrays.append(layers)
            for ext in ('.gtl','.g1','.g2','.gbl','.gts','.gbs','.gto','.gbo'):
                v=art(sp(ext)); m=art(get(z,ext))
                assert m[:len(v)*n]==[(x+i*18_000_000,y,k) for i in range(n) for x,y,k in v],ext
                assert len(m)==len(v)*n+(3 if ext in ('.gtl','.gts') else 0)
            assert nc(get(z,'-PTH.drl'))==[(t,tuple((x+18*i,y) for x,y in co)) for i in range(n) for t,co in frozen]
            vi={(D(r['X_mm_Gerber']),D(r['Y_mm_Gerber'])) for r in csvp(p/'VIA-FILL.csv')}
            actual={co[0] for t,co in nc(get(z,'-PTH.drl')) if t=='T1'}
            assert len(vi)==len(actual)==128*n
            assert all(any(max(abs(x-u),abs(y-v))<=D('.000001') for u,v in actual) for x,y in vi)
            holes=nc(get(z,'-NPTH.drl'))
            assert Counter((t,len(co)) for t,co in holes)=={('T1',1):20*n,('T2',1):3}
            loops,arcs=outline(get(z,'.gm1'))
            assert len(loops)==n+4 and len(arcs)==n*2
            seg=[]
            for k,loop in enumerate(loops):
                assert len(set(loop[:-1]))==len(loop)-1
                if k: assert all(inside(pt,loops[0]) for pt in loop)
                for j,(v,w) in enumerate(zip(loop,loop[1:])):
                    for l,h,sz,a,b in seg:
                        if l==k and (j-h==1 or j==sz-1 and h==0):continue
                        assert not intersects(v,w,a,b),(n,k,j,l,h)
                    seg.append((k,j,len(loop)-1,v,w))
            for tool,((x,y),) in holes:
                # Check drill edge against every routed contour; nominal reserve >=0.5mm.
                px,py=float(x)*1e6,float(y)*1e6
                assert inside((px,py),loops[0]) and not any(inside((px,py),l) for l in loops[1:])
                for _,_,_,(ax,ay),(bx,by) in seg:
                    t=max(0,min(1,((px-ax)*(bx-ax)+(py-ay)*(by-ay))/((bx-ax)**2+(by-ay)**2)))
                    assert math.hypot(px-ax-t*(bx-ax),py-ay-t*(by-ay))>=(.3 if tool=='T1' else 1.0)*1e6+5e5-1
            cpl=csvp(q/'CPL.csv'); bom=csvp(q/'BOM.csv')
            assert {r['Designator'] for r in cpl}=={v for r in bom for v in r['Designator'].split(',')}
            legacy=csvp(source/('CPL-wave-J1.csv' if fitted else 'CPL-hand-J1.csv'))
            assert [(r['Designator'],D(r['Mid X']),D(r['Mid Y']),r['Layer'],D(r['Rotation'])) for r in cpl]==[(r['Designator']+'_'+str(i+1),D(r['Mid X'])+i*18,D(r['Mid Y']),r['Layer'],D(r['Rotation'])) for i in range(n) for r in legacy]
            paste=get(z,'.gtp'); assert paste==get(st,'.gtp')
            flashes=re.findall(r'^X(-?\d+)Y(-?\d+)D03\*$',paste,re.M)
            assert len(flashes)%n==0
            group=len(flashes)//n; first=flashes[:group]
            assert flashes==[(str(int(x)+18_000_000*i),y) for i in range(n) for x,y in first]
            print(n,'J1-fitted' if fitted else 'J1-omitted',f'{len(cpl)} placements; {len(flashes)} paste apertures; {len(vi)} via fill; {4*n} plated slots; {20*n+3} separate NPTH; closed noncrossing profile')
    assert arrays[0]==arrays[1]
print('PASS: all four panel sizes and both stencil variants')

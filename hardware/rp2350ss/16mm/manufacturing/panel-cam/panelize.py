#!/usr/bin/env python3
"""FG16 40.78 mm frozen KiCad CAM -> self-panelized quote sets. See README."""
import argparse,csv,io,re,zipfile
from decimal import Decimal as D
from pathlib import Path

A=argparse.ArgumentParser()
A.add_argument('export',type=Path,help='directory containing gerbers/, review/VIA-FILL.csv and BOM/CPL CSVs from canonical single-board export')
A.add_argument('out',type=Path)
a=A.parse_args()
src=a.export
gbr=src/'gerbers'
def source(ext): return next(gbr.glob('*'+ext))
def rd(p): return p.read_text(encoding='utf-8-sig')
def num(v): return str(int(round(float(v)*1_000_000)))
def gi(x,y): return f'X{num(x)}Y{num(-y)}'
def dxcoord(s,d,fixed):
    def tr(m):
        t=m[1]
        return 'X'+(str(int(t)+int(num(d))) if fixed else f'{D(t)+D(str(d)):.6f}')
    return '\n'.join(re.sub(r'X(-?\d+)' if fixed else r'X(-?[\d.]+)',tr,line) if line.startswith('X') else line for line in s.split('\n'))
def attrs(s,i):
    s=re.sub(r'(%TO\.[CP],)([^,*]+)',lambda m:m[1]+m[2]+'_'+str(i),s)
    return re.sub(r'(%TO\.N,)([^*]+)',lambda m:m[1]+(m[2] if m[2]=='N/C' else f'{i}_{m[2]}'),s)
def paste_body(body,exclude):
    ref=None; out=[]
    for line in body.splitlines():
        if m:=re.fullmatch(r'%TO.C,([^*]+)\*%',line): ref=m[1]
        if not line.startswith('X') or ref not in exclude: out.append(line)
        if line=='%TD*%': ref=None
    return '\n'.join(out)+'\n'
def split(p):
    h,b=rd(p).split('G04 APERTURE END LIST*\n')
    assert b.endswith('M02*\n')
    h=re.sub(r'^%TF.ProjectId,.*\n','',h,flags=re.M)
    return h,b[:-5]
def gerber(p,n,paste_ex=frozenset(),fid=()):
    h,b=split(p)
    if p.suffix=='.gtp':
        b=paste_body(b,paste_ex)
    o=h
    if fid:
        assert '%ADD900' not in h
        o+=f'%ADD900C,{"1.000000" if p.suffix==".gtl" else "2.000000"}*%\n'
    o+='G04 APERTURE END LIST*\n'
    for i in range(n):
        o+='%TD*%\n%LPD*%\nG01*\n'+dxcoord(attrs(b,i+1),18*i,True)
    if fid:
        o+='%TD*%\n%LPD*%\nG01*\nD900*\n'+''.join(gi(x,y)+'D03*\n' for x,y in fid)
    return o+'M02*\n'
def original_drill(n):
    h,b=rd(source('-PTH.drl')).split('%\nG90\nG05\n')
    assert b.endswith('M30\n') and b.startswith('T1\n')
    return h+'%\nG90\nG05\n'+''.join('G05\n'+dxcoord(b[:-4],18*i,False) for i in range(n))+'M30\n'
def npth(tool,holes):
    return ('M48\n; #@! TF.FileFunction,NonPlated,1,4,NPTH\nFMAT,2\nMETRIC\nT1C0.600\nT2C2.000\n%\nG90\nG05\nT1\n'
       +''.join(f'X{x:.6f}Y{-y:.6f}\n' for x,y in holes)+'T2\n'+''.join(f'X{x:.6f}Y{-y:.6f}\n' for x,y in tool)+'M30\n')
def outlines(n,x0,x1,y0,y1):
    h,_=split(source('.gm1'))
    o=[h+'G04 APERTURE END LIST*\nD10*\n']
    counts=[0,0]
    def profile(pts):
        assert pts[0]==pts[-1]
        o.append(gi(*pts[0])+'D02*\n')
        prev=pts[0]
        for pt in pts[1:]:
            if len(pt)==3:
                x,y,cx=pt
                # Entered left-to-right across upper J1 outline; bulges into PCB, Gerber CCW.
                o.append('G75*\nG03*\n'+gi(x,y)+'I'+num(cx-prev[0])+'J0D01*\nG01*\n')
                counts[1]+=1
                prev=(x,y)
            else:
                assert prev!=pt
                o.append(gi(*pt)+'D01*\n')
                prev=pt
        counts[0]+=1
    def rect(l,t,r,b): profile([(l,t),(r,t),(r,b),(l,b),(l,t)])
    rect(x0,y0,x1,y1)
    l,r,t,b=x0+5,x1-5,y0+5,y1-5
    up=[(l,63)]
    dn=[(l,83)]
    for i in range(n):
        x=lambda v:v+18*i
        up.extend([(x(49.4),63),(x(49.4),50),(x(52.8),50),(x(52.8),56.5),(x(53.6),56.5,x(53.2)),
                   (x(61.2),56.5),(x(62),56.5,x(61.6)),(x(62),50),(x(65.4),50),(x(65.4),63)])
        dn.extend([(x(49.4),83),(x(49.4),90.78),(x(65.4),90.78),(x(65.4),83)])
    profile(up+[(r,63),(r,t),(l,t),(l,63)])
    profile(dn+[(r,83),(r,b),(l,b),(l,83)])
    left=l
    for i in range(n):
        rect(left,69,49.4+18*i,77); left=65.4+18*i
    rect(left,69,r,77)
    assert counts==[n+4,2*n],counts
    return ''.join(o)+'M02*\n'
def csvout(rows):
    f=io.StringIO(newline=''); csv.writer(f,lineterminator='\n').writerows(rows); return f.getvalue()
def csvread(p): return list(csv.reader(io.StringIO(rd(p))))
def data(n,with_j1):
    mode='wave-J1' if with_j1 else 'hand-J1' # identifier of legacy input, no assertion about solder process
    bons=csvread(src/f'BOM-{mode}.csv')
    pos=csvread(src/f'CPL-{mode}.csv')
    forbid={'D2','C20','C21'} | (set() if with_j1 else {'J1'})
    fmt=lambda ref,i: ref+'_'+str(i)
    bom=[bons[0]]+[[comment,','.join(fmt(ref,i) for i in range(1,n+1) for ref in refs.split(',')),foot,code] for comment,refs,foot,code in bons[1:]]
    cpl=[pos[0]]+[[fmt(ref,i),f'{D(x)+18*(i-1):.6f}',y,layer,rot] for i in range(1,n+1) for ref,x,y,layer,rot in pos[1:]]
    refs={x[0] for x in cpl[1:]}
    assert len(refs)==len(cpl)-1==(50 if with_j1 else 49)*n
    assert refs=={ref for row in bom[1:] for ref in row[1].split(',')}
    assert not {ref.split('_')[0] for ref in refs} & forbid
    return csvout(bom),csvout(cpl),refs,forbid
def write(p,t): p.write_text(t,encoding='utf-8',newline='\n')
def zipfiles(path,files):
    with zipfile.ZipFile(path,'w',compression=zipfile.ZIP_DEFLATED,compresslevel=9) as z:
        for name,value in sorted(files.items()):
            zi=zipfile.ZipInfo(name,date_time=(2026,12,14,0,0,0)); zi.compress_type=zipfile.ZIP_DEFLATED
            z.writestr(zi,value)
for n in range(1,5):
    p=a.out/f'{n}up'; p.mkdir(parents=True,exist_ok=True)
    w=max(72,16*n+2*(n-1)+14); x0=round(57.4+9*(n-1)-w/2,2); x1=x0+w
    y1=97.78; y0=y1-72
    fid=[(x0+3.85,y0+3.85),(x1-3.85,y0+3.85),(x0+3.85,y1-3.85)]
    tooling=[(x1-3.85,y1-2.5),(x0+2.5,y0+9.85),(x1-2.5,y0+9.85)]
    holes=[(x+18*i,y+.9*j) for i in range(n) for x in (49.15,65.65) for y in (66,80) for j in range(-2,3)]
    base=f'RP2350ss-FG16-a9a941a-{n}up'
    layers={source(ext).name.replace(source(ext).name.split('-fit-')[0]+'-fit',base):gerber(source(ext),n,fid=fid if ext in ('.gtl','.gts') else ()) for ext in ('.gtl','.g1','.g2','.gbl','.gts','.gbs','.gto','.gbo')}
    layers[base+'-Edge_Cuts.gm1']=outlines(n,x0,x1,y0,y1)
    layers[base+'-PTH.drl']=original_drill(n)
    layers[base+'-NPTH.drl']=npth(tooling,holes)
    v=csvread(src/'review/VIA-FILL.csv')
    assert len(v)==129 and all(D(row[2])==D('.20') for row in v[1:])
    write(p/'VIA-FILL.csv',csvout([v[0]+['Child']]+[[f'{D(x)+18*i:.6f}',y,drill,net,uuid,str(i+1)] for i in range(n) for x,y,drill,net,uuid in v[1:]]))
    write(p/'PANEL-COORDINATES.csv',csvout([['Feature','X_mm','Y_mm_signed_Gerber']]+[[f'Child {i+1} J1 socket datum',f'{57.4+18*i:.2f}',-50] for i in range(n)]+[[k,round(x,3),round(-y,3)] for k,ls in [('Fiducial',fid),('Tooling',tooling)] for x,y in ls]))
    for with_j1 in (True,False):
        name='J1-fitted' if with_j1 else 'J1-omitted'
        q=p/name; q.mkdir(exist_ok=True)
        bom,cpl,refs,exclude=data(n,with_j1)
        pst=gerber(source('.gtp'),n,exclude)
        current=None; flashed=set(); j1=0
        for line in pst.splitlines():
            if m:=re.fullmatch(r'%TO.C,([^*]+)\*%',line): current=m[1]
            if line=='%TD*%': current=None
            if re.search(r'D03\*$',line):
                assert current and current in refs,current
                flashed.add(current); j1+=current.startswith('J1_')
        assert flashed==refs,(refs-flashed,flashed-refs)
        assert j1==(12*n if with_j1 else 0)
        zipfiles(q/(base+'-'+name+'-Gerber.zip'),layers|{base+'-F_Paste.gtp':pst})
        zipfiles(q/(base+'-'+name+'-Stencil.zip'),{base+'-F_Paste.gtp':pst})
        write(q/'BOM.csv',bom);write(q/'CPL.csv',cpl)
    print(f'{n}up {w:.2f}x72; 5 bare={5*n}, 2 assembled={2*n}; NPTH mouse={len(holes)}, drills=3, copper-cap={128*n}, SMT={50*n}/{49*n}')

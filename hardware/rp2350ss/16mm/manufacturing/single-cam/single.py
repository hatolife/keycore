#!/usr/bin/env python3
"""Create the frozen FG16 standalone J1-fitted PCBA set from the pinned CAM source ZIP."""
import argparse,csv,io,re,zipfile
from collections import Counter
from decimal import Decimal
from pathlib import Path

p=argparse.ArgumentParser(description=__doc__)
p.add_argument('source',type=Path)
p.add_argument('output',type=Path)
p.add_argument('--fit-d2',action='store_true',help='assemble D2 for pilot evaluation; keep C20/C21 unpopulated')
args=p.parse_args()
out=args.output
out.mkdir(parents=True,exist_ok=True)
def package(path,files):
    with zipfile.ZipFile(path,'w') as z:
        for name,data in sorted(files.items()):
            z.writestr(zipfile.ZipInfo(name,(2026,12,14,0,0,0)),data,compress_type=zipfile.ZIP_DEFLATED)
    with zipfile.ZipFile(path) as z:
        assert z.testzip() is None and {k:z.read(k) for k in z.namelist()}==files

with zipfile.ZipFile(args.source) as z:
    assert z.testzip() is None
    layers={Path(k).name:z.read(k) for k in z.namelist() if k.startswith('gerbers/') and not k.endswith('/')}
    source_bom=z.read('BOM-wave-J1.csv')
    source_cpl=z.read('CPL-wave-J1.csv')
    via=z.read('review/VIA-FILL.csv')
# The legacy filename says “wave”; actual J1 process selection is a CAM decision.
def rows(data): return list(csv.DictReader(io.StringIO(data.decode('utf-8-sig'))))
u3=[r for r in rows(source_bom) if 'U3' in r['Designator'].split(',')]
if len(u3)!=1 or u3[0]['LCSC Part #']!='C2650415' or not u3[0]['Comment'].startswith('SE050C1HQ1/Z01SCZ '):
    raise ValueError('U3: expected SE050C1HQ1/Z01SCZ (C2650415)')
if args.fit_d2:
    # Position was exported without --exclude-dnp from PCB 20870f1. The
    # legacy source variant intentionally has D2 marked DNP in KiCad.
    def append_csv(data,row):
        f=io.StringIO(newline='')
        csv.writer(f).writerow(row)
        return data+f.getvalue().encode('utf-8')
    source_bom=append_csv(source_bom,['WS2812B-2020-V6 — Worldsemi','D2','LED-2020','C52917434'])
    source_cpl=append_csv(source_cpl,['D2','52.620000','-81.420000','Top','90.0'])
refs=[r['Designator'] for r in rows(source_cpl)]
bom={r for row in rows(source_bom) for r in row['Designator'].split(',')}
skip={'C20','C21'} | (set() if args.fit_d2 else {'D2'})
assert len(refs)==len(set(refs))==(51 if args.fit_d2 else 50) and set(refs)==bom and 'J1' in bom and not skip & bom
assert all(row['Layer']=='Top' for row in rows(source_cpl))
assert len(layers)==13
def key(suffix):
    return next(k for k in layers if k.endswith(suffix))
outline=layers[key('.gm1')].decode()
xy=[tuple(map(int,m)) for m in re.findall(r'^X(-?\d+)Y(-?\d+)',outline,re.M)]
x,y=zip(*xy)
assert (min(x),max(x),min(y),max(y))==(49400000,65400000,-90780000,-50000000)
assert outline.count('I-400000J0D01*')==2
npth=layers[key('-NPTH.drl')].decode()
assert not re.search(r'^X',npth,re.M)
pth=layers[key('-PTH.drl')].decode()
assert pth.count('G85')==4
def drills(s):
    tool=None; points={}
    for line in s.splitlines():
        if re.fullmatch(r'T\d+',line): tool=line
        if re.fullmatch(r'X[-\d.]+Y[-\d.]+',line):
            points.setdefault(tool,[]).append(tuple(map(Decimal,re.fullmatch(r'X([-\d.]+)Y([-\d.]+)',line).groups())))
    return points
d=drills(pth)
assert {t:len(cs) for t,cs in d.items()}=={'T1':127,'T3':32}
assert len(rows(via))==127 and all(Decimal(r['Finished_drill_mm'])==Decimal('.20') for r in rows(via))
assert all(any(max(abs(Decimal(r['X_mm_Gerber'])-x),abs(Decimal(r['Y_mm_Gerber'])-y))<=Decimal('.000001') for x,y in d['T1']) for r in rows(via))
fk=key('.gtp')
head,body=layers[fk].decode().split('G04 APERTURE END LIST*\n',1)
current=None; old=Counter(); new=Counter(); keep=[]; aperture=None; before=[]; after=[]
for line in body.splitlines(keepends=True):
    if m:=re.fullmatch(r'%TO.C,([^*]+)\*%\n',line):
        current=m[1]
        if current in skip: continue
    if m:=re.fullmatch(r'(D\d+)\*\n',line): aperture=m[1]
    if line.startswith('X'):
        assert re.fullmatch(r'X-?\d+Y-?\d+D03\*\n',line) and current and aperture
        old[current]+=1; before.append((current,aperture,line))
        if current in skip: continue
        new[current]+=1; after.append((current,aperture,line))
    if line=='%TD*%\n':
        omit=current in skip
        current=None
        if omit: continue
    keep.append(line)
assert set(new)==bom and new['J1']==12 and sum(new.values())==(217 if args.fit_d2 else 213)
assert new['D2']==(4 if args.fit_d2 else 0)
if args.fit_d2:
    corners={(int(x),int(y)) for ref,_,line in after if ref=='D2'
             for x,y in [re.fullmatch(r'X(-?\d+)Y(-?\d+)D03\*\n',line).groups()]}
    assert corners=={(52070000,-80505000),(53170000,-80505000),(52070000,-82335000),(53170000,-82335000)}
assert before!=after and after==[x for x in before if x[0] not in skip]
assert {r for r in old if r not in new}==skip
layers[fk]=(head+'G04 APERTURE END LIST*\n'+''.join(keep)).encode()
base='RP2350SS-FG16-single-J1-fitted'+('-D2-fitted' if args.fit_d2 else '')
package(out/(base+'-Gerber.zip'),layers)
package(out/(base+'-Stencil.zip'),{fk:layers[fk]})
(out/'BOM.csv').write_bytes(source_bom)
(out/'CPL.csv').write_bytes(source_cpl)
(out/'VIA-DRILLS.csv').write_bytes(via)
print('PASS: native 16.00 × 40.78 mm outline with two R0.40 arcs; no panel, tooling holes or rails.')
print('PASS: 4 copper layers; 127 × Ø0.20 mm via drills, 32 × header holes, 4 × plated J1 slots, 0 NPTH.')
print(f'PASS: {len(refs)} BOM/CPL placements; {sum(new.values())} F.Paste flashes including J1 × 12 and D2 × {new['D2']}. Removed {dict((k,old[k]) for k in sorted(skip))}.')

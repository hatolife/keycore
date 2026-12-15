#!/usr/bin/env python3
"""Export the SSS44 interface from the pinned SS44 schematic and FG16 PCB (KiCad Python)."""
import argparse,csv,re,uuid
from pathlib import Path
import pcbnew as k

arg=argparse.ArgumentParser(description=__doc__)
arg.add_argument('ss44_schematic',type=Path)
arg.add_argument('rp2350ss_pcb',type=Path)
arg.add_argument('out',type=Path)
a=arg.parse_args(); a.out.mkdir(parents=True,exist_ok=True)
src=a.ss44_schematic.read_text()
module=k.LoadBoard(str(a.rp2350ss_pcb)); assert module
xy=lambda pt:(round(pt.x/1e6,6),round(pt.y/1e6,6))
locations={}
for fp in module.GetFootprints():
    r=fp.GetReference()
    if r not in ('J2','J3'):continue
    for pd in fp.Pads():
        n=int(pd.GetNumber())
        key=('L' if r=='J2' else 'R')+f'{n:02}'
        locations[key]=(r,n,pd.GetNetname(),xy(pd.GetPosition()),xy(pd.GetDrillSize()))
assert len(locations)==32
cut_y=33.13
locations={key:value for key,value in locations.items() if value[3][1] < 50.+cut_y}
assert len(locations)==26
origin=(57.4,50.)
def normal(pt):return tuple(round(x-y,6) for x,y in zip(pt,origin))
for key,(head,n,net,pt,drill) in locations.items():
    assert normal(pt)==((-7. if head=='J2' else 7.),round(1.38+2.54*(n-1),6))
    assert drill==(1.,1.)
gp={v[2]:key for key,v in locations.items() if v[2].startswith('GP')}
oldmap={str(n):gp['GP'+str(n)] for n in (*range(11),15,26,27,28,29)}
oldmap.update({'30':'L06','31':'L07','32':'R01',
               '28':'R07','27':'R09','26':'R11','5':'R06',
               '29':'L13','10':'L02','1':'R02'})
assert len(oldmap)==19
extra=sorted(locations.keys()-set(oldmap.values()))
assert len(extra)==7

class Node:
    def __init__(self,lo,items): self.lo=lo;self.items=items
    def children(self,tag):return [p for p in self.items if isinstance(p,Node) and p.items and p.items[0]==tag]
    def find(self,tag): return self.children(tag)[0]
    def val(self,tag):return self.find(tag).items[1]
    def text(self): return src[self.lo:self.hi]
tokens=list(re.finditer(r'\(|\)|"(?:\\.|[^"\\])*"|[^\s()]+',src))
def parse(i):
    assert tokens[i][0]=='('
    n=Node(tokens[i].start(),[]); i+=1
    while tokens[i][0]!=')':
        if tokens[i][0]=='(':obj,i=parse(i)
        else:obj=tokens[i][0];i+=1
        n.items.append(obj)
    n.hi=tokens[i].end()
    return n,i+1
tree,i=parse(0); assert i==len(tokens)
old_id='"isw-kbd-lib_symbols:RP2040-Zero"'
sid='RP2350SS_FG16_Trim33'
libid='SSS44:'+sid
footprint='RP2350SS_FG16_Trim33_Reversible'
lib=next(n for n in tree.find('lib_symbols').children('symbol') if n.items[1]==old_id)
inst=next(n for n in tree.children('symbol') if n.val('lib_id')==old_id)
sub=next(n for n in lib.children('symbol') if n.items[1]=='"RP2040-Zero_1_1"')
def pin(num,at,typ):
    x,y,d=at
    return f'(pin {typ} line (at {x} {y} {d}) (length 2.54) (name "{locations[num][2]}" (effects (font (size 1 1)))) (number "{num}" (effects (font (size 0.85 0.85)))))'
pins=[]
for item in sub.children('pin'):
    old=item.val('number').strip('"')
    if old not in oldmap:continue
    num=oldmap[old]
    typ='bidirectional' if locations[num][2].startswith('GP') else 'passive'
    pins.append(pin(num,item.find('at').items[1:],typ))
# Delete the explicit NC markers belonging to the four removed legacy pins.
ix,iy,rotation=map(float,inst.find('at').items[1:]); assert rotation==0.
removed={(round(ix+float(it.find('at').items[1]),2),
          round(iy-float(it.find('at').items[2]),2)) for it in sub.children('pin')
         if it.val('number').strip('"') not in oldmap}
removed_ncs=[it for it in tree.children('no_connect') if tuple(map(float,it.find('at').items[1:])) in removed]
assert len(removed_ncs)==len(removed)==4
extra_anchors={}
for i,num in enumerate(extra):
    px=round((i-4)*2.54,2)
    pins.append(pin(num,(px,-22.86,90),'bidirectional' if locations[num][2].startswith('GP') else 'passive'))
    extra_anchors[num]=(px,-22.86)
def sym(name):
    return f'''(symbol "{name}" (pin_names (offset 0.65)) (exclude_from_sim no) (in_bom yes) (on_board yes)
      (property "Reference" "U" (at 0 17.78 0) (effects (font (size 1.27 1.27))))
      (property "Value" "RP2350SS FG16 Trim 33.13 mm" (at 0 15.24 0) (effects (font (size 1.27 1.27))))
      (property "Footprint" "SSS44:{footprint}" (at 0 0 0) (effects (font (size 1.27 1.27)) (hide yes)))
      (property "Description" "FG16 module: alternative front/rear sites; populate only one" (at 0 0 0) (effects (font (size 1.27 1.27)) (hide yes)))
      (symbol "{sid}_0_1" (rectangle (start -10.16 12.7) (end 10.16 -20.32) (stroke (width 0) (type default)) (fill (type background))))
      (symbol "{sid}_1_1" {' '.join(pins)}))'''
# Preserve the SS44 wires, their anchors, existing NC markers and instance UUIDs.
ix,iy,rotation=map(float,inst.find('at').items[1:]); assert rotation==0.
inst_text=inst.text().replace(old_id,f'"{libid}"').replace('"RP2040-Zero"','"RP2350SS FG16 Trim 33.13 mm"').replace('"_Library:RP2040-Zero-THT_rev"',f'"SSS44:{footprint}"')
for entry in inst.children('pin'):
    if entry.items[1].strip('"') not in oldmap:
        inst_text=inst_text.replace(entry.text(),'')
inst_text=re.sub(r'\(pin "(\d+)"',lambda m:'(pin "'+oldmap[m[1]]+'"',inst_text)
def uid(name):return str(uuid.uuid5(uuid.NAMESPACE_URL,'https://github.com/hatolife/keycore/sss44/interface/'+name))
inst_text=inst_text[:-1]+''.join(f'\n(pin "{k}" (uuid "{uid(k)}"))' for k in extra)+')'
ncs='\n'.join(f'(no_connect (at {ix+x:.2f} {iy-y:.2f}) (uuid "{uid(k+"-nc")}"))' for k,(x,y) in extra_anchors.items())
edits=[(lib.lo,lib.hi,sym(libid)),(inst.lo,inst.hi,inst_text+'\n'+ncs)]+[(it.lo,it.hi,'') for it in removed_ncs]
# Preserve old SS44's TRRS and solder-bridge nets. Insert an assembly
# note without selecting either face electrically on the schematic.
edits.append((tree.hi-1,tree.hi-1,f'(text "TRRS: desk side only. LEFT (F): JP1+JP2. RIGHT (B): JP3+JP4." (at 218.44 167.64 0) (effects (font (size 1.27 1.27))) (uuid "{uid("J1-FACE-NOTE")}"))'))
# Two bridges on the populated face: exchange the legacy GND selectors'
# physical-slot labels, retaining their UUIDs and symbol/footprint identity.
for n in tree.children('global_label'):
    at=tuple(map(float,n.find('at').items[1:3]))
    if at==(208.28,132.08):
        edits.append((n.lo,n.hi,n.text().replace('"jumper_tip"','"jumper_sleeve"')))
    if at==(208.28,157.48):
        edits.append((n.lo,n.hi,n.text().replace('"jumper_sleeve"','"jumper_tip"')))
out=src
for lo,hi,change in sorted(edits,reverse=True):out=out[:lo]+change+out[hi:]
jack=next(n for n in tree.children('symbol') if n.val('lib_id')=='"Connector_Audio:AudioJack4"')
old=jack.text()
out=out.replace(old,old.replace('"AudioJack4"','"MJ-4PP-9"').replace('"_Library:TRRS_MJ-4PP-9_rev"','"SSS44:TRRS_MJ-4PP-9_Reversible"'))
out=out.replace('"_Library:CherryMX_Solder_1u_rev"','"SSS44:CherryMX_Solder_1u_rev"').replace('"_Library:Diode_TH_SMD_rev"','"SSS44:Diode_TH_SMD_rev"').replace('"Jumper:SolderJumper-2_P1.3mm_Open_TrianglePad1.0x1.5mm"','"SSS44:SolderJumper-2_P1.3mm_Open_TrianglePad1.0x1.5mm"')
out=out.replace('(global_label "gnd"','(global_label "GND"').replace('(global_label "vcc"','(global_label "VCC"')
out=out.replace('(project "ss44"','(project "sss44"').replace('(paper "A4")','(paper "A4")\n(title_block (title "sss44 – RP2350SS FG16 Trim 33.13 mm") (comment 1 "Prototype schematic; 33.13 mm trim; physical fit not verified"))')
(a.out/'sss44.kicad_sch').write_text(out)
(a.out/'SSS44.kicad_sym').write_text(f'(kicad_symbol_lib (version 20241209) (generator "eeschema")\n{sym(sid)}\n)\n')

# Module front view: USB side y=0.  Footprint is only a parallel-mount
# alignment reference; a perpendicular assembly needs its own connector layout.
fpdir=a.out/'SSS44.pretty'; fpdir.mkdir(exist_ok=True)
s=[f'(footprint "{footprint}" (version 20241229) (generator "pcbnew") (layer "F.Cu") (descr "FG16 33.13 mm reversible carrier; populate front or rear, not both") (attr through_hole)',
   '(property "Reference" "U" (at 0 -1.5) (layer "F.SilkS") (effects (font (size 1 1) (thickness 0.15))))',
   '(property "Value" "RP2350SS FG16 Trim 33.13 mm" (at 0 34.0) (layer "F.Fab") (effects (font (size 1 1) (thickness 0.15))))',
   '(fp_text user "USB EDGE" (at 0 8.4) (layer "F.Fab") (effects (font (size 0.9 0.9) (thickness 0.15))))',
   '(fp_rect (start -8.25 -0.25) (end 8.25 33.38) (stroke (width 0.05) (type default)) (fill none) (layer "F.CrtYd"))']
for sh in module.GetDrawings():
    if sh.GetLayer()!=k.Edge_Cuts:continue
    m=lambda q:' '.join(map(str,normal(xy(q))))
    beg,end=m(sh.GetStart()),m(sh.GetEnd())
    if min(sh.GetStart().y,sh.GetEnd().y)/1e6 >= 50+cut_y:continue
    if max(sh.GetStart().y,sh.GetEnd().y)/1e6 > 50+cut_y:
        ax,ay=normal(xy(sh.GetStart())); bx,by=normal(xy(sh.GetEnd())); assert ax==bx
        beg=f'{ax} {min(ay,cut_y)}'; end=f'{bx} {min(by,cut_y)}'
    if sh.GetShape()==k.SHAPE_T_ARC: e=f'fp_arc (start {beg}) (mid {m(sh.GetArcMid())}) (end {end})'
    elif sh.GetShape()==k.SHAPE_T_SEGMENT:e=f'fp_line (start {beg}) (end {end})'
    else: raise ValueError(sh.GetShapeStr())
    s.append(f'({e} (stroke (width 0.1) (type default)) (layer "F.Fab"))')
s.append('(fp_line (start -8 33.13) (end 8 33.13) (stroke (width 0.1) (type default)) (layer "F.Fab"))')
# Alternative rear mounting keeps USB at the same end but reflects left/right.
# Move its drill grid 2.54 mm away from the MX bank and 1.27 mm down.
# All thirteen functional pads retain their number in both placements.
roles={'GP23':'ROW0','GP22':'ROW1','GP18':'ROW2','GP15':'ROW3','GP24':'COL0','GP4':'COL1','GP3':'COL2','GP2':'COL3','GP29':'COL4','GP0':'COL5','GP10':'SPLIT_DATA'}
def role(num,net):
    if num=='L07':return 'GND'
    if num=='R01':return '5V_SYS'
    return roles.get(net,'NC')
def mirror(pt):
    return (round(-pt[0]-2.54,6),round(pt[1]+1.27,6))
s.append('(fp_rect (start -10.79 1.02) (end 5.71 34.65) (stroke (width 0.05) (type default)) (fill none) (layer "B.CrtYd"))')
for sh in module.GetDrawings():
    if sh.GetLayer()!=k.Edge_Cuts:continue
    ax,ay=normal(xy(sh.GetStart())); bx,by=normal(xy(sh.GetEnd()))
    if min(ay,by)>=cut_y:continue
    rev=lambda x,y:' '.join(map(str,mirror((x,y))))
    beg,end=rev(ax,min(ay,cut_y)),rev(bx,min(by,cut_y))
    if sh.GetShape()==k.SHAPE_T_ARC:
        mid=rev(*normal(xy(sh.GetArcMid())))
        e=f'fp_arc (start {end}) (mid {mid}) (end {beg})'
    elif sh.GetShape()==k.SHAPE_T_SEGMENT:e=f'fp_line (start {beg}) (end {end})'
    else:raise ValueError(sh.GetShapeStr())
    s.append(f'({e} (stroke (width 0.1) (type default)) (layer "B.Fab"))')
s.append('(fp_line (start -10.54 34.40) (end 5.46 34.40) (stroke (width 0.1) (type default)) (layer "B.Fab"))')
for num,(head,n,net,pt,drill) in sorted(locations.items()):
    x,y=normal(pt)
    sx,sy=mirror((x,y))
    shape='roundrect' if n==1 else 'circle'
    rr='(roundrect_rratio 0.18)' if shape=='roundrect' else ''
    s.append(f'(pad "{num}" thru_hole {shape} (at {x} {y}) (size 1.65 1.65) (drill 1) (layers "*.Cu" "*.Mask") {rr})')
    if role(num,net)=='NC':
        s.append(f'(pad "" np_thru_hole circle (at {sx} {sy}) (size 1 1) (drill 1) (layers "*.Cu" "*.Mask"))')
    else:
        s.append(f'(pad "{num}" thru_hole {shape} (at {sx} {sy}) (size 1.65 1.65) (drill 1) (layers "*.Cu" "*.Mask") {rr})')
(fpdir/(footprint+'.kicad_mod')).write_text('\n'.join(s)+'\n)\n')
(a.out/'sym-lib-table').write_text('(sym_lib_table\n  (version 7)\n  (lib (name "SSS44")(type "KiCad")(uri "${KIPRJMOD}/SSS44.kicad_sym")(options "")(descr "SSS44 local interface"))\n)\n')
(a.out/'fp-lib-table').write_text('(fp_lib_table\n  (version 7)\n  (lib (name "SSS44")(type "KiCad")(uri "${KIPRJMOD}/SSS44.pretty")(options "")(descr "SSS44 local interface"))\n)\n')
if not (a.out/'sss44.kicad_pro').exists():(a.out/'sss44.kicad_pro').write_text('{"meta":{"filename":"sss44.kicad_pro","version":1}}\n')
roles={'GP23':'ROW0','GP22':'ROW1','GP18':'ROW2','GP15':'ROW3','GP24':'COL0','GP4':'COL1','GP3':'COL2','GP2':'COL3','GP29':'COL4','GP0':'COL5','GP10':'SPLIT_DATA'}
with (a.out/'interface.csv').open('w',newline='') as f:
    w=csv.writer(f,lineterminator='\n')
    w.writerow(['Carrier pad','Module header','Module pin','Module net','X mm','Y mm from USB edge','SSS44 reference use','Rear X mm','Rear Y mm'])
    for num,(head,n,net,pt,_) in sorted(locations.items()):
        use=roles.get(net,'Reserved / NC')
        if num=='L07':use='GND'
        if num=='R01':use='5V_SYS: single-source prototype only'
        w.writerow([num,head,n,net,*normal(pt),use,*mirror(normal(pt))])

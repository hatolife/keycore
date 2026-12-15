#!/usr/bin/env python3
"""Create the explicitly unrouted-in-part sss44 carrier placement from SS44 and FG16 pad data."""
import argparse,re,uuid
from pathlib import Path
import pcbnew as k
p=argparse.ArgumentParser(description=__doc__)
p.add_argument('legacy',type=Path,help='original SS44 PCB 3647d10')
p.add_argument('out',type=Path)
a=p.parse_args()
here=Path(__file__).resolve().parent
b=k.LoadBoard(str(a.legacy)); assert b and b.GetCopperLayerCount()==2
v=lambda x,y:k.VECTOR2I(k.FromMM(x),k.FromMM(y))
mm=lambda i:i/1e6
fp_old=next(f for f in b.GetFootprints() if f.GetReference()=='U1')
assert fp_old.GetValue()=='RP2040-Zero'
module=k.FootprintLoad(str(here/'SSS44.pretty'),'RP2350SS_FG16_ParallelReference')
assert module and len(module.Pads())==32
module.SetFPID(k.LIB_ID('SSS44','RP2350SS_FG16_ParallelReference'))
module.SetReference('U1'); module.SetValue('RP2350SS FG 16 mm')
module.SetPath(fp_old.GetPath())
module.SetPosition(v(54,36.40))
pinmap={'L01':'col_6','L02':'col_5','L03':'col_4','L04':'col_3','L05':'col_2','L07':'gnd','L08':'col_1',
        'R01':'vcc','R02':'data','R03':'row_1','R04':'row_2','R05':'row_3','R13':'row_4'}
nets={str(n.GetNetname()):n for n in b.GetNetsByNetcode().values()}
for q in module.Pads():
    if q.GetNumber() in pinmap:q.SetNet(nets[pinmap[q.GetNumber()]])
for o in list(b.GetFootprints()):
    n=o.GetReference()
    if n=='J1':o.Move(v(0,6.5))
    elif n in ('JP2','JP4'):o.Move(v(-3.0,5.0))
b.RemoveNative(fp_old)
for z in list(b.Zones()):
    # Filled planes from the original placement would no longer be valid.
    if not z.GetIsRuleArea():b.RemoveNative(z)
def bay(pt):return mm(pt.x)<62.30 and mm(pt.y)<79.10
cnt=0
for t in list(b.GetTracks()):
    s=t.GetNetname()
    matrix=re.fullmatch(r'(?:row|col)_\d+',s)
    keep=bool(re.fullmatch(r'Net-\(D\d+-A\)',s) or matrix and not (bay(t.GetStart()) or bay(t.GetEnd())))
    if keep:cnt+=1
    else:b.RemoveNative(t)
b.Add(module)
# Save no manufacturing output. Prominent warning is on the carrier's drawings layer.
note=k.PCB_TEXT(b)
note.SetLayer(k.Dwgs_User);note.SetPosition(v(110,39.0));note.SetText("sss44 • placement draft • DO NOT FABRICATE")
note.SetTextSize(v(1.0,1.0));note.SetTextThickness(k.FromMM(.15));b.Add(note)
assert cnt>0
k.SaveBoard(str(a.out),b)
print('Retained original matrix copper objects:',cnt)

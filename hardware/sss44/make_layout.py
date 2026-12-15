#!/usr/bin/env python3
"""Build the trim-33 carrier from the pinned SS44 layout and explicit routing waypoints."""
import argparse,csv,re
from pathlib import Path
import pcbnew as k
p=argparse.ArgumentParser(description=__doc__)
p.add_argument('legacy',type=Path)
p.add_argument('out',type=Path)
p.add_argument('--refresh-footprints',action='store_true')
a=p.parse_args()
here=Path(__file__).resolve().parent
b=k.LoadBoard(str(a.legacy)); assert b and b.GetCopperLayerCount()==2
v=lambda x,y:k.VECTOR2I(round(x*1e6),round(y*1e6))
xy=lambda pt:(pt.x/1e6,pt.y/1e6)
fps={f.GetReference():f for f in b.GetFootprints()}
for n in b.GetNetsByNetcode().values():
    if n.GetNetname() in ('gnd','vcc'):n.SetNetname(n.GetNetname().upper())
nets={str(n.GetNetname()):n for n in b.GetNetsByNetcode().values()}
def replace(ref, name, value, pos):
    f=k.FootprintLoad(str(here/'SSS44.pretty'),name)
    assert f
    f.SetFPID(k.LIB_ID('SSS44',name))
    f.SetReference(ref);f.SetValue(value);f.SetPath(fps[ref].GetPath());f.SetPosition(v(*pos))
    b.RemoveNative(fps[ref]);b.Add(f);fps[ref]=f
    return f
def pin(ref,i,layer=None):
    q=[p for p in fps[ref].Pads() if p.GetNumber()==i and (layer is None or p.IsOnLayer(layer))]
    assert len(q)==1,(ref,i,layer);return xy(q[0].GetPosition())
def u2(num, rear=False):
    q=sorted((xy(p.GetPosition()) for p in fps['U1'].Pads() if p.GetNumber()==num), key=lambda q:q[1])
    assert len(q)==2
    return q[int(rear)]
def wire(net,lay,*points,width=.24):
    for p,q in zip(points,points[1:]):
        if p==q:continue
        t=k.PCB_TRACK(b);t.SetStart(v(*p));t.SetEnd(v(*q));t.SetWidth(k.FromMM(width))
        t.SetLayer(lay);t.SetNet(nets[net]);b.Add(t)
def via(net,pt):
    t=k.PCB_VIA(b);t.SetPosition(v(*pt));t.SetViaType(k.VIATYPE_THROUGH);t.SetLayerPair(k.F_Cu,k.B_Cu)
    t.SetWidth(k.FromMM(.64));t.SetDrill(k.FromMM(.30));t.SetNet(nets[net]);b.Add(t)
F,B=k.F_Cu,k.B_Cu
m=replace('U1','RP2350SS_FG16_Trim33_Reversible','RP2350SS FG16 Trim 33.13 mm',(53.25,36.40))
pinmap={'L01':'col_6','R02':'col_5','L03':'col_4','L04':'col_3','L05':'col_2','L07':'GND','R06':'col_1',
        'R01':'VCC','L13':'data','R07':'row_1','R09':'row_2','R11':'row_3','R13':'row_4'}
with (here/'interface.csv').open() as fp:
    module_net={r['Carrier pad']:r['Module net'] for r in csv.DictReader(fp)}
for pad in m.Pads():
    pn=pad.GetNumber()
    if not pn:continue
    name=pinmap.get(pn,f'unconnected-(U1-{module_net[pn]}-Pad{pn})')
    if name not in nets:
        net=k.NETINFO_ITEM(b,name);b.Add(net);nets[name]=net
    pad.SetNet(nets[name])
assert len(m.Pads())==52
m.Reference().SetVisible(False)
# Four open solder bridges. Select the pair on the jack's fitted face.
for ref, ctr in {'JP1':(49.65,73.116786),'JP2':(49.65,77.516786),
                 'JP3':(49.65,77.516786),'JP4':(49.65,73.116786)}.items():
    f=fps[ref]
    f.SetOrientationDegrees(0)
    f.SetPosition(v(*ctr))
    one=next(p for p in f.Pads() if p.GetNumber()=='1')
    if one.GetPosition().x>f.GetPosition().x:
        f.SetOrientationDegrees(180)
    if ref in ('JP2','JP4'):
        one.SetNet(nets['jumper_sleeve' if ref=='JP2' else 'jumper_tip'])
j=replace('J1','TRRS_MJ-4PP-9_Reversible','MJ-4PP-9',(34.881,75.316786))
desc=j.GetField(k.FIELD_T_DESCRIPTION)
if desc:desc.SetText('Audio Jack, 4 Poles (TRRS)')
jmap={'R1':'data','R2':'unconnected-(J1-PadR2)','T':'jumper_tip','S':'jumper_sleeve'}
for pad in j.Pads():
    if pad.GetNumber():pad.SetNet(nets[jmap[pad.GetNumber()]])
# Physical silkscreen reads upright from the desk side of each half.
# The TRRS jack and both solder bridges are populated on that same face.
def desk_silk(side, hand, top, bottom):
    rear=(side==k.B_SilkS)
    def label(tx,x,y,size):
        t=k.PCB_TEXT(b);t.SetLayer(side);t.SetPosition(v(x,y))
        t.SetText(tx);t.SetTextSize(v(size,size));t.SetTextThickness(k.FromMM(.14))
        t.SetMirrored(rear);b.Add(t)
    label(hand+' DESK: CLOSE '+str(top)+'+'+str(bottom),44.5,83.5,.86)
    for ref in (top,bottom):
        _,y=xy(fps['JP'+str(ref)].GetPosition())
        label('JP'+str(ref),53.15,y,.92)
    label('TRRS VD-G',42.0,86.4,.86)
desk_silk(k.F_SilkS,'LEFT',1,2)
desk_silk(k.B_SilkS,'RIGHT',3,4)
# The original switch and diode geometries are unchanged. Transfer legacy
# graphics that clip soldermask to the matching fabrication layer.
legacy_fps={}
holes=sorted((f for f in b.GetFootprints() if f.GetReference()=='Ref**'),
             key=lambda f:xy(f.GetPosition()))
for i,f in enumerate(holes,1):
    f.SetReference(f'H{i}');f.SetAttributes(f.GetAttributes()|k.FP_BOARD_ONLY)
for f in b.GetFootprints():
    if f==j or f==m:continue
    fpname=f.GetFPIDAsString().split(':')[-1]
    f.SetFPID(k.LIB_ID('SSS44',fpname))
    for g in f.GraphicalItems():
        if g.GetLayer() in (k.F_SilkS,k.B_SilkS):
            g.SetLayer(k.F_Fab if g.GetLayer()==k.F_SilkS else k.B_Fab)
    for field in (f.Reference(),f.Value()):
        if field.GetLayer() in (k.F_SilkS,k.B_SilkS):
            field.SetLayer(k.F_Fab if field.GetLayer()==k.F_SilkS else k.B_Fab)
    if f.GetReference().startswith('D'):
        for pd in f.Pads():
            # The thin same-net bridge ties the SMD and axial diode options.
            # Cover it with mask and exclude it from the solder-paste stencil.
            sz=pd.GetSize()
            if min(sz.x,sz.y)==221000:
                ls=pd.GetLayerSet()
                for layer in (k.F_Mask,k.B_Mask,k.F_Paste,k.B_Paste):ls.RemoveLayer(layer)
                pd.SetLayerSet(ls)
    if f.GetReference() in ('SW1','D1','JP1','H1'):
        legacy_fps[fpname]=f
if a.refresh_footprints:
    plugin=k.PCB_IO_KICAD_SEXPR()
    for f in legacy_fps.values():plugin.FootprintSave(str(here/'SSS44.pretty'),f)
for item in b.GetDrawings():
    if item.GetClass()=='PCB_TEXT' and item.GetText().startswith('jumper for'):
        b.RemoveNative(item)
for z in list(b.Zones()):
    if not z.GetIsRuleArea():b.RemoveNative(z)
def bay(pt):return pt.x<62300000 and pt.y<79100000
for t in list(b.GetTracks()):
    s=t.GetNetname()
    keep=bool(re.fullmatch(r'Net-\(D\d+-A\)',s) or re.fullmatch(r'(?:row|col)_\d+',s) and not (bay(t.GetStart()) or bay(t.GetEnd())))
    if s=='col_6' and (64.5,41.2) in (xy(t.GetStart()),xy(t.GetEnd())):keep=False
    if (s,xy(t.GetStart())) in {('col_4',(63.048629,42.92)),('row_3',(61.849,91.524))}:keep=False
    if not keep:b.RemoveNative(t)
# Explicit fan-outs follow below.
route=here/'route_waypoints.py'
if route.exists():exec(compile(route.read_text(),str(route),'exec'))
k.SaveBoard(str(a.out),b)

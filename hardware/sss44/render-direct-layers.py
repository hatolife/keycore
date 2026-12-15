#!/usr/bin/env python3
"""Render the sss44 carrier like the RP2350SS layer overview."""
import argparse,csv,importlib.util,math,subprocess,xml.etree.ElementTree as ET
from hashlib import sha1
from html import escape
from pathlib import Path
import pcbnew as k
here=Path(__file__).resolve().parent
spec=importlib.util.spec_from_file_location('rp_format',here.parent/'rp2350ss'/'render-direct-labels.py')
r=importlib.util.module_from_spec(spec);spec.loader.exec_module(r)
p=argparse.ArgumentParser(description=__doc__);p.add_argument('--png',action='store_true');a=p.parse_args()
pcb=here/'sss44.kicad_pcb';d=r.Drawing(pcb)
raw=pcb.read_bytes();blob=sha1(f'blob {len(raw)}\0'.encode()+raw).hexdigest()[:7]
layers=(k.F_Cu,k.B_Cu)
assert d.board.GetCopperLayerCount()==2
assert all(d.saved_pours(layer) for layer in layers), 'Save both filled GND zones before rendering'
pins={z['Carrier pad']:z['Module net'] for z in csv.DictReader((here/'interface.csv').open())}
def top_parts(rear=False):
    out=[]
    for f in d.fps:
        n=f.GetReference();x,y=r.xy(f.GetPosition())
        if n.startswith('SW'):
            # Show the nominal MX switch housing without obscuring its pads.
            out.append(f'<rect class="switch-body" x="{x-7}" y="{y-7}" width="14" height="14" rx="1" fill="#6c8996" fill-opacity=".23" stroke="#9cb6c1" stroke-width=".22"><title>{n} · MX body envelope</title></rect>')
            out.append(r.txt(x,y-4.6,n,.95,'#fcfcf3',bold=True,halo=r.BOARD))
        elif n=='J1':
            fl=k.B_Fab if rear else k.F_Fab
            box=next(g for g in f.GraphicalItems() if g.GetClass()=='PCB_SHAPE' and g.GetLayer()==fl and g.GetShape()==k.SHAPE_T_RECT)
            (lx,ty),(rx,by)=r.xy(box.GetStart()),r.xy(box.GetEnd())
            lx,rx=sorted((lx,rx));ty,by=sorted((ty,by))
            out.append(f'<rect class="trrs-body" x="{lx}" y="{ty}" width="{rx-lx}" height="{by-ty}" fill="#b99c68" fill-opacity=".29" stroke="#b99c68" stroke-width=".20"><title>J1 · MJ-4PP-9 · same position on both faces · populate one</title></rect>')
            out.append(r.txt(lx+2.5,ty-.65,'J1 · MJ-4PP-9',.67,'#ffeac0',anchor='start',bold=True,halo=r.BOARD))
            out.append(r.txt(lx+2.5,by+1.5,'T / R1 / R2 / S:  VCC / DATA / NC / GND',.53,'#ffeac0',anchor='start',halo=r.BOARD))
            pick='RIGHT DESK: CLOSE JP3 + JP4' if rear else 'LEFT DESK: CLOSE JP1 + JP2'
            out.append(r.txt(lx+3,by+5.6,pick,.84,'#ffeac0',anchor='start',bold=True,halo=r.BOARD))
        elif n=='U1':
            fl=k.B_Fab if rear else k.F_Fab
            x,y=(x-2.54,y+1.27) if rear else (x,y)
            out.append(f'<rect class="module-body" x="{x-8}" y="{y}" width="16" height="33.13" fill="#203548" fill-opacity=".55" stroke="#ffdc83" stroke-width=".27" stroke-dasharray=".55 .32"><title>U1 · RP2350SS FG16 33.13 mm · {"rear" if rear else "front"}</title></rect>')
            for g in f.GraphicalItems():
                if g.GetClass()!='PCB_SHAPE' or g.GetLayer()!=fl:continue
                if g.GetShape()==k.SHAPE_T_SEGMENT:out.append(r.line(r.xy(g.GetStart()),r.xy(g.GetEnd()),'#a8c2c9',.18))
                elif g.GetShape()==k.SHAPE_T_ARC:
                    a1,m,b1=(r.xy(q) for q in (g.GetStart(),g.GetArcMid(),g.GetEnd()))
                    out.extend((r.line(a1,m,'#a8c2c9',.18),r.line(m,b1,'#a8c2c9',.18)))
            out.append(r.txt(x,y+4.2,'USB ↑',1.0,'#ffe16a',bold=True))
            out.append(r.txt(x,y+22.0,'U1 · '+('REAR' if rear else 'FRONT'),1.0,'#e6f8f8',bold=True))
            out.append(r.txt(x,y+24.0,'RP2350SS',.90,'#e6f8f8',bold=True))
            out.append(r.txt(x,y+25.5,'FG16 · 33.13 mm',.85,'#e6f8f8'))
        elif n.startswith('D'):
            x,y=r.xy(f.GetPosition())
            out.append(f'<rect x="{x-1.25}" y="{y-.5}" width="2.5" height="1.0" rx=".16" fill="#584238" stroke="#d9b383" stroke-width=".13"><title>{n} · SMD diode body; cathode marking at pad 1</title></rect>')
            cath=next(p for p in f.Pads() if p.GetNumber()=='1')
            cx,_=r.xy(cath.GetPosition());mark=x+(-.90 if cx<x else .90)
            out.append(r.line((mark,y-.44),(mark,y+.44),'#ffe1a0',.18))
            out.append(r.txt(x,y-1,n,.67,'#fff0d4',bold=True,halo=r.BOARD))
        elif n.startswith('JP') and f.GetLayer()==(k.B_Cu if rear else k.F_Cu):
            box=f.GetBoundingBox(False,False)
            x,y=r.xy(box.GetOrigin())
            out.append(r.txt(x,y-.26,n,.62,'#c6d8dc',anchor='start',bold=True,halo=r.BOARD))
    return ''.join(out)
def pad_notes(active, top, rear):
    out=[]
    for ref,pad in d.pad_objects:
        n=pad.GetNumber()
        if not n or not top and not pad.IsOnLayer(active[0]):continue
        if top and not pad.IsOnLayer(k.B_Cu if rear else k.F_Cu):continue
        x,y=r.xy(pad.GetPosition()); net=pad.GetNetname()
        sx,sy=r.xy(pad.GetSize())
        if ref=='U1':
            # Pin text is inside the module, never over the drilled hole.
            mirror=x in (43.71,57.71)
            if top and mirror!=rear:continue
            left=n.startswith('L')!=mirror; nx=x+(1.0 if left else -1.0)
            out.append(r.txt(nx,y+.18,n+' '+pins[n],.51,'#eefaff',anchor='start' if left else 'end',halo=r.BOARD))
            if top and n in ('L01','R01'):
                out.append(f'<circle class="pin1" cx="{x}" cy="{y-1.18}" r=".30" fill="#ffe16a" stroke="#182321" stroke-width=".10"/>')
        elif sx>=.8 or sy>=.8:
            label=r.show_net(net)
            if ref=='J1' and n in ('T','S'):n='T/S'
            if label.startswith('Net-(D'):label=label.replace('Net-(','').replace(')','')
            out.append(r.txt(x,y+max(.76,sy*.42),n+' '+label,.43,'#f8f7e4',halo=r.BOARD))
            if top and ref.startswith('D') and n=='1':
                out.append(r.txt(x,y-.85,'K',.53,'#ffefbc',bold=True,halo=r.BOARD))
    return ''.join(out)
def trace_names(active):
    out=[]
    for lay in active:
        best={}
        for t in d.tracks[lay]:
            x,y=r.xy(t.GetStart());u,v=r.xy(t.GetEnd());n=t.GetNetname()
            l=math.hypot(u-x,v-y)
            if l>0 and l>best.get(n,(0,))[0]:best[n]=(l,x,y,u,v)
        for n,(l,x,y,u,v) in best.items():
            if n.startswith('unconnected-'):n='R2 (NC)'
            if n.startswith('Net-(D'):n=n.removeprefix('Net-(').removesuffix(')')
            rot=(math.degrees(math.atan2(v-y,u-x))+90)%180-90
            out.append(r.txt((x+u)/2,(y+v)/2,n,min(.60,max(.35,l/(len(n)*.70))),'#fff',bold=True,angle=rot,halo=r.BOARD))
    return ''.join(out)
def panel(top,active,rear=False):
    layer=None if top else active[0]
    body=f'<path class="pcb-outline" d="{d.outline}" fill="{r.BOARD}" stroke="#8caf9d" stroke-width=".22" fill-rule="evenodd"/>'
    pour=d.saved_pours((k.B_Cu if rear else k.F_Cu) if top else layer)
    return body+pour+(top_parts(rear) if top else '')+'<g clip-path="url(#pcb)">'+d.draw_tracks(active)+d.via_shapes()+d.pads(top and not rear,k.B_Cu if rear else layer)+trace_names(active)+pad_notes(active,top,rear)+'</g>'+('' if top else d.keepouts(layer))
m,gap,top=3.0,3.2,21
w=2*m+4*d.w+3*gap;h=top+d.h+3.4
doc=[f'<svg xmlns="http://www.w3.org/2000/svg" viewBox="0 0 {w} {h}" width="9600" height="{9600*h/w:.0f}" role="img">',
     '<title>sss44 direct layers – routing and assembly</title>',
     '<desc>Two copper layers and top assembly. All carrier nets routed, ground pours saved; physical fit and powered prototype test not yet confirmed.</desc>',
     f'<defs><clipPath id="pcb"><path d="{d.outline}" fill-rule="evenodd"/></clipPath></defs>',
     '<rect width="100%" height="100%" fill="#eef3f0"/>','<g font-family="DejaVu Sans,sans-serif">',
     r.txt(m,6.1,'sss44 / RP2350SS FG16',3.65,'#142d2a',anchor='start',bold=True),
     r.txt(m,10.2,'ROUTED PROTOTYPE · PCB FIT / POWER TEST PENDING · PCB '+blob,1.65,'#805128',anchor='start',bold=True),
     r.txt(m,13.3,'All views from front · 16 × 33.13 mm module · 26 holes per face · CAD views from front · rear assembly shown through PCB',1.35,'#33564d',anchor='start')]
for i,(name,act) in enumerate((('Front Assembly · LEFT desk side',layers),('Rear Assembly · RIGHT desk side',layers),('A · F.Cu',(k.F_Cu,)),('B · B.Cu',(k.B_Cu,)))):
    x=m+i*(d.w+gap)
    doc.extend((r.txt(x+d.w/2,18.65,name,2.12,'#142d2a',bold=True),
                f'<g transform="translate({x} {top}) translate({-d.x} {-d.y})">{panel(i<2,act,i==1)}</g>'))
doc+=['</g></svg>']
out=here/'sss44-direct-layers.svg'
out.write_text('\n'.join(doc)+'\n');ET.parse(out)
if a.png:subprocess.run(['inkscape',str(out),'--export-width=9600','--export-filename='+str(out.with_suffix('.png'))],check=True)

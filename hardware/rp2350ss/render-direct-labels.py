#!/usr/bin/env python3
"""Draw directly labelled RP2350ss layer grids from KiCad PCB files."""
import argparse
from collections import defaultdict
from hashlib import sha1
from html import escape
from math import atan2, degrees, hypot
from pathlib import Path
import subprocess
import xml.etree.ElementTree as ET

import pcbnew as k

VARIANTS = (
    ('14.8mm', 'rp2350ss.kicad_pcb', 'RP2350ss-A2-14.8mm', 'Astra A2 • 14.8 mm'),
    ('16mm', 'rp2350ss-fg-16mm-slim3-fit.kicad_pcb', 'RP2350ss-FG-16mm', 'FG • 16 mm'),
)
LAYERS = (k.F_Cu, k.In1_Cu, k.In2_Cu, k.B_Cu)
NAMES = dict(zip(LAYERS, ('A · F.Cu', 'B · In1.Cu', 'C · In2.Cu', 'D · B.Cu')))
COLORS = dict(zip(LAYERS, ('#ef6e80', '#67d2a3', '#ffc36a', '#78bafa')))
BOARD = '#153b34'
DARK = '#0b211f'


def mm(n):
    return n / 1_000_000


def xy(v):
    return mm(v.x), mm(v.y)


def natural_ref(fp):
    return fp.GetReference()


def poly_path(poly):
    groups = []
    for i in range(poly.OutlineCount()):
        for n in range(1+poly.HoleCount(i)):
            p = poly.COutline(i) if n == 0 else poly.CHole(i, n-1)
            pts = [xy(p.CPoint(j)) for j in range(p.PointCount())]
            if pts:
                groups.append('M'+'L'.join(f'{x:.5f},{y:.5f}' for x,y in pts)+'Z')
    return ''.join(groups)


def txt(x, y, name, size, color, *, anchor='middle', bold=False, angle=0,
        halo=None, role=None):
    turn = f' transform="rotate({angle:.3f} {x:.4f} {y:.4f})"' if angle else ''
    outline = (' paint-order="stroke" stroke-linejoin="round"'
               f' stroke="{halo}" stroke-width="{size*.31:.4f}"') if halo else ''
    mark = f' class="{role}"' if role else ''
    return (f'<text x="{x:.4f}" y="{y:.4f}" text-anchor="{anchor}" fill="{color}" '
            f'font-size="{size:.4f}" font-weight="{700 if bold else 500}"'
            f'{turn}{outline}{mark}>{escape(name)}</text>')


def line(a, b, color, width, attributes='', title=None):
    x,y = a
    u,v = b
    return (f'<line x1="{x}" y1="{y}" x2="{u}" y2="{v}" stroke="{color}" '
            f'stroke-width="{width:.4f}" stroke-linecap="round" {attributes}>'
            +(f'<title>{escape(title)}</title>' if title else '')+'</line>')


def show_net(net):
    return 'NC' if net.startswith('unconnected-(') else net or '—'


def fit(label, dim, cap):
    return min(cap, dim/(max(len(label),1)*.64))


class Drawing:
    def __init__(self, source):
        self.board = b = k.LoadBoard(str(source))
        self.fps = sorted(b.GetFootprints(),key=natural_ref)
        bounds=b.GetBoardEdgesBoundingBox()
        self.x, self.y=xy(bounds.GetOrigin())
        self.w, self.h=xy(bounds.GetSize())
        outline=k.SHAPE_POLY_SET()
        if not b.GetBoardPolygonOutlines(outline, False):
            raise ValueError('PCB outline is not closed')
        self.outline=poly_path(outline)
        self.tracks=defaultdict(list)
        self.vias=[]
        for t in b.GetTracks():
            typ=t.GetClass()
            if typ=='PCB_TRACK':
                self.tracks[t.GetLayer()].append(t)
            elif typ=='PCB_VIA':
                self.vias.append(t)
            else:
                raise ValueError(f'Unsupported board object: {typ}')
        self.pad_objects = [(f.GetReference(),p) for f in self.fps for p in f.Pads()]

    def grid(self):
        out=[]
        for i in range(1,5):
            x=self.x+i*self.w/5
            out.append(line((x,self.y),(x,self.y+self.h),'#41645b',.023))
        for i in range(1,int(self.h/2.54)+1):
            y=self.y+i*2.54
            out.append(line((self.x,y),(self.x+self.w,y),'#41645b',.023))
        return ''.join(out)

    def component_bodies(self):
        out=['<g opacity=".9">']
        for f in self.fps:
            if f.GetReference() in ('J2','J3') or f.GetReference().startswith('TP'):
                continue
            for g in f.GraphicalItems():
                if g.GetClass()!='PCB_SHAPE' or g.GetLayer()!=k.F_Fab:
                    continue
                a,b=xy(g.GetStart()),xy(g.GetEnd())
                if g.GetShape()==k.SHAPE_T_SEGMENT:
                    out.append(line(a,b,'#80b9c7',.045,'stroke-dasharray=".16 .08"'))
                elif g.GetShape()==k.SHAPE_T_RECT:
                    x,y=min(a[0],b[0]),min(a[1],b[1])
                    out.append(f'<rect x="{x}" y="{y}" width="{abs(a[0]-b[0])}" height="{abs(a[1]-b[1])}" fill="none" stroke="#80b9c7" stroke-width=".045" stroke-dasharray=".16 .08"/>')
        return ''.join(out)+'</g>'

    def draw_tracks(self, active):
        out=[]
        for layer in active:
            opacity=1 if len(active)==1 or layer==k.F_Cu else .43
            out.append(f'<g opacity="{opacity}" fill="none">')
            for t in self.tracks[layer]:
                net=t.GetNetname()
                out.append(line(xy(t.GetStart()),xy(t.GetEnd()),COLORS[layer],
                                mm(t.GetWidth()),'class="copper-track"',f'{net} · {NAMES[layer]}'))
            out.append('</g>')
        return ''.join(out)

    def drill(self, p):
        x,y=xy(p.GetPosition())
        w,h=xy(p.GetDrillSize())
        if not w or not h:
            return ''
        return (f'<rect x="{-w/2}" y="{-h/2}" width="{w}" height="{h}" rx="{min(w,h)/2}" '
                f'fill="{DARK}" transform="translate({x} {y}) rotate({-p.GetOrientationDegrees()})"/>')

    def pads(self, top):
        out=[]
        for ref,p in self.pad_objects:
            n=p.GetNumber()
            net=p.GetNetname()
            x,y=xy(p.GetPosition())
            drill=p.GetDrillSize().x>0
            header=ref in ('J2','J3')
            if not top and not drill:
                continue
            export_layer = k.F_Cu if p.IsOnLayer(k.F_Cu) else k.B_Cu
            poly=p.GetEffectivePolygon(export_layer)
            path=poly_path(poly)
            full=(f'{ref}.{n}' if n else f'{ref} mechanical')+f' | {net or "no net"}'
            out.append(f'<g><title>{escape(full)}</title>')
            if path:
                color='#d9bb79' if net or header or n else '#79928c'
                out.append(f'<path d="{path}" fill="{color}" stroke="#ffe0a0" stroke-width=".017" fill-rule="evenodd"/>')
            out.append(self.drill(p))
            out.append('</g>')
        return ''.join(out)

    def direct_pad_names(self, top):
        out=[]
        for ref,p in self.pad_objects:
            n,net=p.GetNumber(),p.GetNetname()
            if not n or (not top and ref not in ('J2','J3')):
                continue
            x,y=xy(p.GetPosition())
            w,h=xy(p.GetSize())
            key=f'{ref}.{n}'
            signal=show_net(net)
            if ref in ('J2','J3'):
                out.append(txt(x,y-.12,key,.192,'#e7f2ed',role='pad-id'))
                out.append(txt(x,y+.177,signal,fit(signal,.91,.275),'#ffffff',bold=True,role='pad-net'))
            else:
                angle=-p.GetOrientationDegrees()
                if h>w:
                    w,h=h,w
                    angle+=90
                angle=(angle+90)%180-90
                fs=min(h*.345,fit(key,w*.90,.20),fit(signal,w*.94,.20))
                # For rotated pads apply rotation to both text baselines together.
                out.append(f'<g transform="translate({x} {y}) rotate({angle})"><title>{escape(key+" | "+(net or "no net"))}</title>')
                out.append(txt(0,-.15*fs,key,fs,DARK,bold=True,role='pad-id'))
                out.append(txt(0,.96*fs,signal,fs,DARK,role='pad-net'))
                out.append('</g>')
        return ''.join(out)

    def via_shapes(self):
        out=[]
        for v in self.vias:
            x,y=xy(v.GetPosition())
            od=mm(v.GetWidth(k.F_Cu))/2
            hole=mm(v.GetDrillValue())/2
            out.append(f'<g><title>{escape(v.GetNetname())} · via</title><circle cx="{x}" cy="{y}" r="{od}" fill="#d4b476"/><circle cx="{x}" cy="{y}" r="{hole}" fill="{DARK}"/></g>')
        return ''.join(out)

    def trace_labels(self, active):
        out=[]
        chosen=[]
        for layer in active:
            nets=defaultdict(list)
            for t in self.tracks[layer]:
                a,b=xy(t.GetStart()),xy(t.GetEnd())
                dist=hypot(b[0]-a[0],b[1]-a[1])
                nets[t.GetNetname()].append((dist,a,b))
            for net,segs in sorted(nets.items()):
                label=show_net(net)
                for i,(length,a,b) in enumerate(sorted(segs,reverse=True)):
                    # Selected candidate segment of each net; add repeats when a
                    # long run crosses a different part of the board.
                    if i>0 and length<2.7:
                        break
                    x,y=(a[0]+b[0])/2,(a[1]+b[1])/2
                    sz=max(.135,fit(label,length*.84,.188))
                    rad=max(.25,min(.72,len(label)*sz*.27))
                    if i and any(hypot(x-u,y-v)<1.3 for u,v,_ in chosen):
                        continue
                    if any(hypot(x-u,y-v)<(r+rad)*.66 for u,v,r in chosen):
                        continue
                    angle=(degrees(atan2(b[1]-a[1],b[0]-a[0]))+90)%180-90
                    out.append(txt(x,y+sz*.22,label,sz,'#ffffff',bold=True,angle=angle,
                                   halo=DARK,role='trace-net'))
                    chosen.append((x,y,rad))
        return ''.join(out)

    def component_labels(self):
        out=[]
        for fp in self.fps:
            ref=fp.GetReference()
            if ref in ('J2','J3'):
                continue
            coords=[p.GetBoundingBox() for p in fp.Pads()]
            if not coords:
                continue
            x=mm(min(box.GetX() for box in coords))
            y=mm(min(box.GetY() for box in coords))-.08
            if ref=='J1':
                x=mm(fp.GetPosition().x)
            out.append(txt(x,y,ref,.27,'#bce9f3',anchor='start',bold=True,halo=BOARD,role='component-id'))
        return ''.join(out)

    def panel(self, top, active):
        return (f'<path d="{self.outline}" fill="{BOARD}" stroke="#85a59a" stroke-width=".054" fill-rule="evenodd"/>'
                +'<g clip-path="url(#board-edge)">'+self.grid()
                +(self.component_bodies() if top else '')+self.draw_tracks(active)
                +self.via_shapes()+self.pads(top)+self.trace_labels(active)
                +self.direct_pad_names(top)+(self.component_labels() if top else '')+'</g>')


def render(source, out, title, png, only_top=False):
    d=Drawing(source)
    raw=source.read_bytes()
    blob=sha1(f'blob {len(raw)}\0'.encode()+raw).hexdigest()[:7]
    panels=[('Top assembly · A–D',LAYERS)]
    if not only_top:
        panels.extend((NAMES[n],(n,)) for n in LAYERS)
    margin,gap,top=1.1,.64,5.7
    w=2*margin+len(panels)*d.w+(len(panels)-1)*gap
    h=top+d.h+1.18
    label_space='All four layers overlaid' if only_top else 'All views from the front'
    doc=[
        f'<svg xmlns="http://www.w3.org/2000/svg" width="{w*42:.0f}" height="{h*42:.0f}" viewBox="0 0 {w} {h}" role="img">',
        f'<title>RP2350ss {escape(title)} | Direct labels</title>',
        '<desc>Component references and pad/net names are printed on the board. Each copper panel labels its traces. Plane fills are hidden for visibility. Not for fabrication.</desc>',
        f'<defs><clipPath id="board-edge"><path d="{d.outline}" clip-rule="evenodd"/></clipPath></defs>',
        '<rect width="100%" height="100%" fill="#eef3f0"/>',
        '<g font-family="DejaVu Sans,sans-serif">',
        txt(margin,1.52,'RP2350ss / '+title,fit('RP2350ss / '+title,w-2*margin,.89),'#142d2a',anchor='start',bold=True),
        txt(margin,2.55,f'PCB {blob}  ·  {label_space}',.35,'#33564d',anchor='start'),
        txt(margin,3.34,'Plane fills hidden · NC = unconnected pad · Not for fabrication',.32,'#33564d',anchor='start'),
    ]
    for i,(name,layers) in enumerate(panels):
        x=margin+i*(d.w+gap)
        doc.append(txt(x+d.w/2,5.03,name,.55,'#142d2a',bold=True))
        doc.append(f'<g transform="translate({x} {top}) translate({-d.x} {-d.y})">{d.panel(i==0,layers)}</g>')
    doc+=['</g></svg>']
    out.write_text('\n'.join(doc)+'\n',encoding='utf-8')
    ET.parse(out)
    if png:
        args=['--export-width=1920'] if only_top else ['--export-width=4800']
        subprocess.run(['inkscape',str(out),*args,
                        '--export-filename='+str(out.with_suffix('.png'))],check=True,
                       stdout=subprocess.DEVNULL)


def main():
    parser=argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--png',action='store_true',help='also render PNG with Inkscape')
    args=parser.parse_args()
    root=Path(__file__).resolve().parent
    for folder,pcb,name,title in VARIANTS:
        path=root/folder
        render(path/pcb,path/(name+'-direct-layers.svg'),title,args.png)
        render(path/pcb,path/(name+'-direct-top.svg'),title,args.png,True)


if __name__=='__main__':
    main()

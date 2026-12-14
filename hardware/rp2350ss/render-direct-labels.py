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
POUR_COLORS = {'GND': '#39635d', '3V3': '#625943'}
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
        self.cut_marks = []
        marks=[g for g in b.GetDrawings() if g.GetLayer()==k.Dwgs_User]
        notes=[g for g in marks if g.GetClass()=='PCB_TEXT' and
               g.GetText().startswith('OPTIONAL CUT ')]
        for g in marks:
            if g.GetClass()!='PCB_SHAPE' or g.GetShape()!=k.SHAPE_T_SEGMENT:
                continue
            a,bp=xy(g.GetStart()),xy(g.GetEnd())
            if a[1]!=bp[1] or abs(a[0]-bp[0])<self.w*.98:
                continue
            matching=[t for t in notes if abs(xy(t.GetPosition())[1]-a[1])<1.0]
            if len(matching)==1:
                self.cut_marks.append((a,bp,matching[0].GetText()))
        self.rule_areas = [
            (z.GetZoneName(), poly_path(z.Outline()),
             tuple(layer for layer in LAYERS if z.IsOnLayer(layer)),
             z.GetDoNotAllowTracks(), z.GetDoNotAllowVias(), z.GetDoNotAllowPads(),
             z.GetDoNotAllowZoneFills(), z.GetDoNotAllowFootprints())
            for z in b.Zones() if z.GetIsRuleArea() and z.HasKeepoutParametersSet()
        ]

    def saved_pours(self, layer):
        # Draw stored copper, not zone boundaries or keepouts.
        out = []
        for z in self.board.Zones():
            if z.GetIsRuleArea() or not z.IsOnLayer(layer):
                continue
            shape = poly_path(z.GetFilledPolysList(layer))
            if not shape:
                continue
            net = z.GetNetname()
            color = POUR_COLORS.get(net, '#52556d')
            title = escape(f'{self.board.GetLayerName(layer)} · saved {net} copper pour')
            out.append(f'<path class="saved-pour" data-net="{escape(net)}" d="{shape}" '
                       f'fill="{color}" fill-rule="evenodd"><title>{title}</title></path>')
        return ''.join(out)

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

    def assembly_parts(self):
        # Use F.Fab package outlines, not pad bounds or courtyard clearances.
        # J1 spans its own milled recess and is deliberately outside the board clip.
        out=['<g class="assembly-parts">']
        for f in self.fps:
            ref=f.GetReference()
            fab=[g for g in f.GraphicalItems()
                 if g.GetClass()=='PCB_SHAPE' and g.GetLayer()==k.F_Fab]
            if not fab:
                continue  # bare pin-header and test-pad footprints
            color, opacity = (
                ('#d0ddea',.49) if ref=='J1' else
                ('#a4b6c2',.80) if ref.startswith(('SW','X')) else
                ('#29343c',.88) if ref.startswith(('U','R','L')) or ref=='D1' else
                ('#e8ece4',.82) if ref=='D2' else ('#957651',.87))
            out.append(f'<g class="assembly-component" data-ref="{escape(ref, quote=True)}">'
                       f'<title>{escape(ref+" · "+f.GetValue()+" · F.Fab")}</title>')
            rects=[]
            for g in fab:
                a,b=xy(g.GetStart()),xy(g.GetEnd())
                if g.GetShape()==k.SHAPE_T_RECT:
                    x,y=min(a[0],b[0]),min(a[1],b[1])
                    w,h=abs(a[0]-b[0]),abs(a[1]-b[1])
                    out.append(f'<rect x="{x}" y="{y}" width="{w}" height="{h}" fill="{color}" '
                               f'fill-opacity="{opacity}" stroke="#bac9cb" stroke-opacity=".76" stroke-width=".046"/>')
                    rects.append((x,y,w,h))
                elif g.GetShape()==k.SHAPE_T_SEGMENT:
                    out.append(line(a,b,'#bac9cb',.045))
                elif g.GetShape()==k.SHAPE_T_POLY:
                    pp=poly_path(g.GetPolyShape())
                    out.append(f'<path d="{pp}" fill="{color}" fill-opacity="{opacity}" '
                               'stroke="#bac9cb" stroke-width=".046" fill-rule="evenodd"/>')
                elif g.GetShape()==k.SHAPE_T_CIRCLE:
                    cx,cy=xy(g.GetCenter())
                    out.append(f'<circle cx="{cx}" cy="{cy}" r="{mm(g.GetRadius())}" '
                               f'fill="{color}" fill-opacity="{opacity}" stroke="#bac9cb" stroke-width=".046"/>')
            if rects:
                x,y,w,h=max(rects,key=lambda box: box[2]*box[3])
                if ref.startswith('SW'):
                    # Actuator glyph is illustrative; its surrounding body is exact.
                    out.append(f'<circle class="actuator-glyph" cx="{x+w/2}" cy="{y+h/2}" '
                               f'r="{min(w,h)*.29}" fill="#213638" fill-opacity=".9"/>')
                lum='#ffffff' if ref.startswith(('U','R','SW','L')) or ref=='D1' else '#112729'
                fs=min(.36,h*.40,fit(ref,w*.85,.36))
                out.append(txt(x+w/2,y+h/2+fs*.35,ref,fs,lum,bold=True,
                               halo=None if ref!='J1' else '#d8e3e5',role='assembly-ref'))
            out.append('</g>')
        return ''.join(out)+'</g>'

    def assembly_orientation(self):
        """Draw inspection marks over the labels, based on KiCad pad numbers."""
        pins={'U1':'1','U2':'1','U3':'1','U4':'1','U5':'1','X1':'1',
              'D2':'1','L1':'1','J1':'A1B12'}
        out=['<g class="assembly-orientation" aria-label="Assembly orientation marks">']
        for f in self.fps:
            ref=f.GetReference()
            rects=[g for g in f.GraphicalItems() if g.GetClass()=='PCB_SHAPE'
                   and g.GetLayer()==k.F_Fab and g.GetShape()==k.SHAPE_T_RECT]
            if not rects or (ref not in pins and ref!='D1'):
                continue
            box=max(rects,key=lambda g: abs((g.GetEnd().x-g.GetStart().x)*(g.GetEnd().y-g.GetStart().y)))
            a,b=xy(box.GetStart()),xy(box.GetEnd())
            x0,x1=sorted((a[0],b[0]))
            y0,y1=sorted((a[1],b[1]))
            pads={p.GetNumber():p for p in f.Pads()}
            if ref=='D1':
                if not {'1','2'}<=pads.keys():
                    continue
                cath,an=xy(pads['1'].GetPosition()),xy(pads['2'].GetPosition())
                # PMEG2010ER uses pad 1 for K; derive the stripe orientation from K -> A,
                # so that footprint rotations never invert the rendered band.
                dx,dy=an[0]-cath[0],an[1]-cath[1]
                length=hypot(dx,dy)
                dx,dy=dx/length,dy/length
                half=min(x1-x0,y1-y0)*.31
                cx=(x0+x1)/2-dx*(abs(dx)*(x1-x0)+abs(dy)*(y1-y0))*.33
                cy=(y0+y1)/2-dy*(abs(dx)*(x1-x0)+abs(dy)*(y1-y0))*.33
                end1=(cx+dy*half,cy-dx*half)
                end2=(cx-dy*half,cy+dx*half)
                out.append(line(end1,end2,'#172332',.30))
                out.append(line(end1,end2,'#ffe16a',.20,
                                'class="assembly-cathode" data-ref="D1" data-pad="1"',
                                'D1 · cathode band · pad 1 (K)'))
            elif pins[ref] in pads:
                px,py=xy(pads[pins[ref]].GetPosition())
                rad=min(.17,min(x1-x0,y1-y0)*.082)
                inset=rad+.12
                cx,cy=max(x0+inset,min(x1-inset,px)),max(y0+inset,min(y1-inset,py))
                if ref=='L1':
                    circles=[g for g in f.GraphicalItems() if g.GetClass()=='PCB_SHAPE'
                             and g.GetLayer()==k.F_Fab and g.GetShape()==k.SHAPE_T_CIRCLE]
                    if circles:
                        cx,cy=xy(circles[0].GetCenter())
                pin_label='A1/B12' if ref=='J1' else '1'
                out.append(f'<circle class="assembly-pin1" data-ref="{escape(ref,quote=True)}" '
                           f'data-pad="{escape(pin_label,quote=True)}" cx="{cx:.5f}" cy="{cy:.5f}" '
                           f'r="{rad:.4f}" fill="#ffe16a" stroke="#172332" stroke-width=".055">'
                           f'<title>{escape(ref+" · pad "+pin_label)}</title></circle>')
        return ''.join(out)+'</g>'

    def keepouts(self,layer):
        restrictions=('tracks','vias','pads','pours','footprints')
        out=[f'<g class="keepout-overlay" data-layer="{NAMES[layer].split()[-1]}">']
        for name,path,layers,*prohibited in self.rule_areas:
            if layer not in layers:
                continue
            flags=', '.join(s for s,off in zip(restrictions,prohibited) if off)
            # A dense dash distinguishes regions that also exclude vias/pours.
            style='#ffb370' if prohibited[1] else '#f5afdf'
            dash='.22 .105' if prohibited[1] else '.19 .13'
            out.append(f'<path class="keepout" data-forbidden="{flags}" d="{path}" '
                       f'fill="{style}" fill-opacity=".09" stroke="{style}" stroke-width=".071" '
                       f'stroke-dasharray="{dash}" fill-rule="evenodd">'
                       f'<title>{escape(name+" | Forbidden: "+flags)}</title></path>')
        return ''.join(out)+'</g>'

    def optional_cut(self):
        out=[]
        for a,b,label in self.cut_marks:
            label=label.removesuffix(' FROM USB EDGE')
            out.append(line(a,b,'#f4dda4',.042,
                            'class="optional-cut" stroke-dasharray=".33 .17"',label))
            out.append(txt((a[0]+b[0])/2,a[1]-.16,label,.23,'#f4dda4',
                           bold=True,halo=DARK,role='optional-cut-label'))
        return ''.join(out)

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

    def pads(self, top, layer=None):
        out=[]
        for ref,p in self.pad_objects:
            n=p.GetNumber()
            net=p.GetNetname()
            x,y=xy(p.GetPosition())
            drill=p.GetDrillSize().x>0
            header=ref in ('J2','J3')
            if not top and not drill and (layer is None or not p.IsOnLayer(layer)):
                continue
            export_layer = layer if layer is not None else (
                k.F_Cu if p.IsOnLayer(k.F_Cu) else k.B_Cu)
            # Nonplated mechanical holes still appear even without layer copper.
            path=poly_path(p.GetEffectivePolygon(export_layer)) if (
                layer is None or p.IsOnLayer(layer)) else ''
            full=(f'{ref}.{n}' if n else f'{ref} mechanical')+f' | {net or "no net"}'
            out.append(f'<g><title>{escape(full)}</title>')
            if path:
                color='#d9bb79' if net or header or n else '#79928c'
                klass=' class="copper-pad"' if layer is not None else ''
                out.append(f'<path{klass} d="{path}" fill="{color}" stroke="#ffe0a0" stroke-width=".017" fill-rule="evenodd"/>')
            out.append(self.drill(p))
            out.append('</g>')
        return ''.join(out)

    def direct_pad_names(self, top, layer=None):
        out=[]
        for ref,p in self.pad_objects:
            n,net=p.GetNumber(),p.GetNetname()
            if not n or (not top and ref not in ('J2','J3') and
                         (layer is None or not p.IsOnLayer(layer))):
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

    def trace_labels(self, active, complete=False):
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
                placed=False
                for i,(length,a,b) in enumerate(sorted(segs,reverse=True)):
                    # Selected candidate segment of each net; add repeats when a
                    # long run crosses a different part of the board.
                    if i>0 and length<2.7 and (not complete or placed):
                        break
                    x,y=(a[0]+b[0])/2,(a[1]+b[1])/2
                    sz=max(.135,fit(label,length*.84,.188))
                    rad=max(.25,min(.72,len(label)*sz*.27))
                    if i and (not complete or placed) and any(hypot(x-u,y-v)<1.3 for u,v,_ in chosen):
                        continue
                    if any(hypot(x-u,y-v)<(r+rad)*.66 for u,v,r in chosen):
                        continue
                    angle=(degrees(atan2(b[1]-a[1],b[0]-a[0]))+90)%180-90
                    out.append(txt(x,y+sz*.22,label,sz,'#ffffff',bold=True,angle=angle,
                                   halo=DARK,role='trace-net'))
                    chosen.append((x,y,rad))
                    placed=True
                if complete and not placed:
                    _, a, b = max(segs)
                    ax, ay = (a[0]+b[0])/2, (a[1]+b[1])/2
                    sz = .135
                    rad = max(.27, min(.80, len(label)*sz*.30))
                    choices = []
                    for gap in (.42,.60,.82,1.10,1.48,1.85):
                        for dx,dy in ((1,0),(-1,0),(0,1),(0,-1),(1,1),(1,-1),(-1,1),(-1,-1)):
                            x,y = ax+dx*gap, ay+dy*gap
                            if not (self.x+rad<x<self.x+self.w-rad and self.y+.24<y<self.y+self.h-.24):
                                continue
                            crowd = sum(max(0,(rad+r)*.84-hypot(x-u,y-v)) for u,v,r in chosen)
                            choices.append((crowd,gap*(abs(dx)+abs(dy)),x,y))
                    _,_,x,y = min(choices,default=(0,0,ax,ay))
                    out.append(line((ax,ay),(x,y),COLORS[layer],.028,'class="trace-net-leader" opacity=".75"'))
                    out.append(txt(x,y+sz*.22,label,sz,'#ffffff',bold=True,halo=DARK,role='trace-net'))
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

    def panel(self, top, active, detailed=False):
        if detailed:
            layer=None if top else active[0]
            copper=(f'<path d="{self.outline}" fill="{BOARD}" stroke="#85a59a" '
                    'stroke-width=".054" fill-rule="evenodd"/>'
                    +'<g clip-path="url(#board-edge)">'+self.saved_pours(k.F_Cu if top else layer)+self.grid()
                    +self.draw_tracks(active)+self.via_shapes()+self.pads(top,layer)+'</g>')
            # Keepouts can cross the edge, including milled material beneath J1.
            overlay=self.assembly_parts() if top else self.keepouts(layer)
            return (copper+overlay+'<g clip-path="url(#board-edge)">'
                    +self.trace_labels(active,complete=True)+self.direct_pad_names(top,layer)+self.optional_cut()+'</g>'
                    +(self.assembly_orientation() if top and abs(self.w-16)<.1 else ''))

        return (f'<path d="{self.outline}" fill="{BOARD}" stroke="#85a59a" stroke-width=".054" fill-rule="evenodd"/>'
                +'<g clip-path="url(#board-edge)">'+self.grid()
                +(self.component_bodies() if top else '')+self.draw_tracks(active)
                +self.via_shapes()+self.pads(top)+self.trace_labels(active)
                +self.direct_pad_names(top)+(self.component_labels() if top else '')+'</g>')


def render(source, out, title, png, only_top=False, detailed=False):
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
    copper_panels = detailed and not only_top
    fill_desc = ('Saved copper is drawn in its own layer panel; Top assembly shows the F.Cu pour below the all-layer routes.'
                 if copper_panels else 'Plane fills are hidden for visibility.')
    doc=[
        f'<svg xmlns="http://www.w3.org/2000/svg" width="{w*42:.0f}" height="{h*42:.0f}" viewBox="0 0 {w} {h}" role="img">',
        f'<title>RP2350ss {escape(title)} | Direct labels</title>',
        f'<desc>Component references and pad/net names are printed on the board. Each copper panel labels its traces. {fill_desc} Not for fabrication.</desc>',
        f'<defs><clipPath id="board-edge"><path d="{d.outline}" clip-rule="evenodd"/></clipPath></defs>',
        '<rect width="100%" height="100%" fill="#eef3f0"/>',
        '<g font-family="DejaVu Sans,sans-serif">',
        txt(margin,1.52,'RP2350ss / '+title,fit('RP2350ss / '+title,w-2*margin,.89),'#142d2a',anchor='start',bold=True),
        txt(margin,2.55,f'PCB {blob}  ·  {label_space}',.35,'#33564d',anchor='start'),
        txt(margin,3.34,('Saved pours in A–D · Top assembly shows F.Cu pour · NC = unconnected pad · Not for fabrication' if copper_panels else 'Plane fills hidden · NC = unconnected pad · Not for fabrication'),.32,'#33564d',anchor='start'),
    ]
    if detailed and not only_top:
        legend = 'Dashed: routing or copper exclusions · hover for details in SVG'
        for offset, net in ((0,'GND'),(3.5,'3V3')):
            doc.append(f'<rect x="{margin+offset}" y="3.76" width=".44" height=".29" fill="{POUR_COLORS[net]}"/>')
            doc.append(txt(margin+offset+.61,4.02,net+' pour',.31,'#33564d',anchor='start'))
        doc.append(txt(margin+8.1,4.02,legend,.31,'#33564d',anchor='start'))
        if abs(d.w-16)<.1:
            doc.append(f'<circle cx="{margin+27.3}" cy="3.91" r=".14" fill="#ffe16a" stroke="#172332" stroke-width=".045"/>')
            doc.append(txt(margin+27.62,4.02,'Pin 1 (J1: A1/B12)',.31,'#33564d',anchor='start'))
            doc.append(line((margin+34.2,3.91),(margin+34.68,3.91),'#172332',.22))
            doc.append(line((margin+34.2,3.91),(margin+34.68,3.91),'#ffe16a',.14))
            doc.append(txt(margin+34.96,4.02,'D1 cathode (K)',.31,'#33564d',anchor='start'))
    for i,(name,layers) in enumerate(panels):
        x=margin+i*(d.w+gap)
        doc.append(txt(x+d.w/2,5.03,name,.55,'#142d2a',bold=True))
        doc.append(f'<g transform="translate({x} {top}) translate({-d.x} {-d.y})">{d.panel(i==0,layers,detailed)}</g>')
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
    parser.add_argument('--variant',choices=[v[0] for v in VARIANTS],help='render only this board variant')
    args=parser.parse_args()
    root=Path(__file__).resolve().parent
    for folder,pcb,name,title in VARIANTS:
        if args.variant and args.variant != folder:
            continue
        path=root/folder
        detailed=folder=='16mm'
        render(path/pcb,path/(name+'-direct-layers.svg'),title,args.png,detailed=detailed)
        if not detailed:
            render(path/pcb,path/(name+'-direct-top.svg'),title,args.png,True,detailed)


if __name__=='__main__':
    main()

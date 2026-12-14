"""Named top assembly artwork for render-layer-grids.py, from KiCad board data."""
from html import escape as E
from pathlib import Path
import re
import subprocess

import pcbnew as k

COPPER = (
    (k.B_Cu, 'D / B.Cu', '#2d63bd'),
    (k.In2_Cu, 'C / In2.Cu', '#bc670c'),
    (k.In1_Cu, 'B / In1.Cu', '#087e5d'),
    (k.F_Cu, 'A / F.Cu', '#bf2440'),
)
BY_LAYER = {layer: (name, color) for layer, name, color in COPPER}


def key(s):
    return [int(v) if v.isdigit() else v for v in re.split(r'(\d+)', s)]


def mm(v):
    return v / 1_000_000


def xy(p):
    return mm(p.x), mm(p.y)


def string(x, y, s, size=12, color='#233449', weight=400, anchor='start'):
    return (f'<text x="{x:.4f}" y="{y:.4f}" font-size="{size}" fill="{color}" '
            f'font-weight="{weight}" text-anchor="{anchor}">{E(str(s))}</text>')


def named_pad(p):
    return p.GetNumber() or '—', p.GetNetname() or 'no net'


class Assembly:
    def __init__(self, pcb, fab, pad_plot, view):
        self.board = k.LoadBoard(str(pcb))
        self.fps = sorted(self.board.GetFootprints(), key=lambda fp: key(fp.GetReference()))
        self.view = view
        extent = self.board.GetBoardEdgesBoundingBox()
        self.origin = xy(extent.GetOrigin())
        self.fab = (fab.replace('fill:#000000', 'fill:#7b90a2')
                       .replace('stroke:#000000', 'stroke:#61788c'))
        self.pad_plot = pad_plot
        self.nets = {}
        tracks = {layer: [] for layer, _, _ in COPPER}
        vias = []
        hit = []
        reference_marks = []
        for track in self.board.GetTracks():
            typ = track.GetClass()
            n = track.GetNetname() or 'no net'
            if typ == 'PCB_VIA':
                x, y = xy(track.GetPosition())
                vias.append(f'<circle cx="{x}" cy="{y}" r="{mm(track.GetDrillValue())/2}" fill="#fff" stroke="#39495e" stroke-width=".028"><title>Via / {E(n)}</title></circle>')
                continue
            if typ != 'PCB_TRACK':
                raise ValueError(f'Unsupported trace geometry: {typ}')
            layer = track.GetLayer()
            name, color = BY_LAYER[layer]
            self.nets.setdefault(n, set()).add(layer)
            a, b = xy(track.GetStart()), xy(track.GetEnd())
            tracks[layer].append(
                f'<line x1="{a[0]}" y1="{a[1]}" x2="{b[0]}" y2="{b[1]}" '
                f'stroke="{color}" stroke-width="{mm(track.GetWidth())}"><title>{E(n)} | {name}</title></line>')
        for fp in self.fps:
            ref, value = fp.GetReference(), fp.GetValue()
            for p in fp.Pads():
                number, net = named_pad(p)
                x, y = xy(p.GetPosition())
                w, h = xy(p.GetSize())
                hit.append(
                    f'<rect x="{-w/2}" y="{-h/2}" width="{w}" height="{h}" '
                    f'transform="translate({x} {y}) rotate({-p.GetOrientationDegrees()})" '
                    f'fill="#fff" fill-opacity="0" pointer-events="all"><title>{E(ref)}.{E(number)} | {E(net)} | {E(value)}</title></rect>')
            if not ref.startswith(('J2', 'J3')):
                x, y = xy(fp.GetPosition())
                reference_marks.append(f'<circle cx="{x}" cy="{y}" r=".06" fill="#333" />')
        self.tracks = tracks
        self.vias = ''.join(vias)
        self.hit = ''.join(hit)
        self.reference_marks = ''.join(reference_marks)

    def copper(self):
        return ''.join(
            f'<g stroke-linecap="round" opacity="{.88 if layer == k.F_Cu else .68}">' +
            ''.join(self.tracks[layer]) + '</g>' for layer, _, _ in COPPER)

    def overlay(self):
        # Pad shapes and outlines are KiCad's own plot. The separate track
        # geometry is exact, with a per-segment layer and net name as SVG title.
        x, y = self.origin
        move = f'translate({-x} {-y})'
        return (f'<g opacity=".51">{self.pad_plot}</g>' +
                f'<g transform="{move}">{self.copper()}</g>' +
                f'<g opacity=".65" pointer-events="none">{self.fab}</g>' +
                f'<g transform="{move}">{self.vias}{self.hit}</g>')

    def references(self, left, right, top, scale, panel_w, origin):
        x0, y0 = origin
        center = x0 + panel_w/(2*scale)
        grouped = [[], []]
        for f in self.fps:
            r = f.GetReference()
            if r in ('J2', 'J3'):
                continue
            pts = [xy(p.GetPosition()) for p in f.Pads()]
            x, y = (sum(p[i] for p in pts)/len(pts) for i in range(2))
            grouped[int(x > center)].append((x, y, r))
        art = []
        for i, rows in enumerate(grouped):
            prev = top-17
            for x, y, ref in sorted(rows, key=lambda p:(p[1], p[0], p[2])):
                ax, ay = left+(x-x0)*scale, top+(y-y0)*scale
                ly = max(ay, prev+17)
                prev = ly
                lx = right+31 if i else left-31
                elbow = right+14 if i else left-14
                anchor = 'start' if i else 'end'
                art.append(f'<path d="M{ax:.2f} {ay:.2f}L{elbow:.2f} {ly:.2f}H{lx:.2f}" fill="none" stroke="#61788c" stroke-width=".55" opacity=".65"/><circle cx="{ax:.2f}" cy="{ay:.2f}" r="1.26" fill="#233449"/>')
                art.append(string(lx+(4 if i else -4),ly+3.4,ref,10.5,'#1b3347',700,anchor))
        for fp in self.fps:
            ref = fp.GetReference()
            if ref not in ('J2','J3'):
                continue
            for p in fp.Pads():
                x, y = xy(p.GetPosition())
                number, net = named_pad(p)
                ax, ay = left+(x-x0)*scale, top+(y-y0)*scale
                # Label in the unused narrow outside strip, without crossing
                # the rest of the board. Full net names are in the pad key.
                side = -1 if x<center else 1
                art.append(string(ax, ay-2.75, number, 6.15, '#122337', 700, 'middle') +
                           string(ax, ay+5.35, net, 6.05, '#122337', 700, 'middle'))
            art.append(string(left+5 if ref=='J2' else right-5, top-9,ref,11,
                              '#1b3347',700,'start' if ref=='J2' else 'end'))
        return ''.join(art)

    def standalone(self, path, title, blob, png):
        # Complete searchable pad key; columns are balanced by footprint
        # (never split a footprint across columns).
        scale, map_x, map_y = 28, 85, 160
        _, _, bw, bh = self.view
        left, top = self.board.GetBoardEdgesBoundingBox().GetX(), self.board.GetBoardEdgesBoundingBox().GetY()
        board_w = bw*scale
        rail = 190+board_w
        card_w = 237
        cols = [[], [], [], []]
        heights = [0]*len(cols)
        for f in sorted(self.fps, key=lambda q:(-len(list(q.Pads())),key(q.GetReference()))):
            rows = sorted([named_pad(p) for p in f.Pads()], key=lambda row:key(row[0]))
            i = min(range(len(cols)), key=heights.__getitem__)
            cols[i].append((f.GetReference(), f.GetValue(), rows))
            heights[i] += 47+13*len(rows)
        panel_bottom = max(map_y+bh*scale+75, 150+max(heights))
        nets_area = 259
        w, h = rail+len(cols)*card_w+26, panel_bottom+nets_area
        out = [f'<svg xmlns="http://www.w3.org/2000/svg" width="{w:.0f}" height="{h:.0f}" viewBox="0 0 {w} {h}" role="img">',
               f'<title>Named top assembly — RP2350ss {E(title)}</title>',
               '<desc>Exact KiCad board geometry, four copper layers, component designators and named pad key. Review drawing only.</desc>',
               '<rect width="100%" height="100%" fill="#eff4f8"/>',
               '<g font-family="DejaVu Sans,sans-serif">',
               string(24,36,f'RP2350ss  /  {title}',23,'#122337',700),
               string(24,68,'Top assembly  /  Components, four copper layers & named pads',28,'#122337',700),
               string(24,95,f'PCB {blob}  /  Front view  /  Each pad is keyed by reference and pad number  /  Zone fills omitted for clarity',12)]
        for i, (_, name, color) in enumerate(reversed(COPPER)):
            x = 24+i*121
            out += [f'<path d="M{x} 119h16" stroke="{color}" stroke-width="4"/>',string(x+23,123,name,12,color,700)]
        out += [f'<rect x="19" y="138" width="{rail-27}" height="{panel_bottom-146}" rx="9" fill="#fff" stroke="#ced9e3"/>',
                f'<g transform="translate({map_x} {map_y}) scale({scale})">{self.overlay()}</g>']
        # Fit-page plots are translated to board-local coordinates by KiCad;
        # overlay wraps physical-coordinate tracks/hits to that same origin.
        out.append(self.references(map_x,map_x+board_w,map_y,scale,board_w,(mm(left),mm(top))))
        for i, cards in enumerate(cols):
            y, x = 151, rail+i*card_w
            for ref, value, rows in sorted(cards,key=lambda q:(not q[0].startswith(('J','U')),key(q[0]))):
                card_h = 38+13*len(rows)
                out.append(f'<rect x="{x}" y="{y}" width="{card_w-9}" height="{card_h}" rx="5" fill="#fff" stroke="#d3dfe8"/>')
                out.append(string(x+8,y+17,ref,13,'#122337',700))
                out.append(string(x+52,y+17,value,10))
                for n,(number, net) in enumerate(rows):
                    yy = y+35+13*n
                    out.append(f'<g data-pad="{E(ref+"."+number,quote=True)}">')
                    out.append(string(x+9,yy,number,9.5,'#415771',700))
                    out.append(string(x+48,yy,net,10.3,'#122337'))
                    out.append('</g>')
                y += card_h+9
        out.append(string(24,panel_bottom+24,'Trace net index  /  name and copper layer(s)',15,'#122337',700))
        for i, (name,layers) in enumerate(sorted(self.nets.items(), key=lambda t:key(t[0]))):
            x, y = 24+i%6*((w-42)/6), panel_bottom+48+i//6*14
            ids = ' '.join(BY_LAYER[k][0][0] for k in sorted(layers,key=lambda k:BY_LAYER[k][0]))
            out.append(string(x,y,f'{name}   [{ids}]',9.6))
        out += ['</g></svg>']
        path.write_text('\n'.join(out)+'\n',encoding='utf-8')
        if png:
            subprocess.run(['inkscape',str(path),'--export-width=3600',
                            '--export-filename='+str(path.with_suffix('.png'))],
                           check=True,stdout=subprocess.DEVNULL)
        return {ref:sum(1 for p in f.Pads()) for f in self.fps for ref in [f.GetReference()]}

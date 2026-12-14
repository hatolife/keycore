#!/usr/bin/env python3
"""Plot RP2350ss copper and a top assembly view from the saved PCB (KiCad CLI + Inkscape)."""
import argparse
import hashlib
from html import escape
from pathlib import Path
import re
import subprocess
import tempfile
import xml.etree.ElementTree as ET

from assembly_view import Assembly


VARIANTS = (
    ('14.8mm', 'rp2350ss.kicad_pcb', 'RP2350ss-A2-14.8mm', 'Astra A2 / 14.8 mm'),
    ('16mm', 'rp2350ss-fg-16mm-slim3-fit.kicad_pcb', 'RP2350ss-FG-16mm', 'FG / 16 mm'),
)
PANELS = (
    ('Top assembly', 'F.Fab', '#b45309'),
    ('A / F.Cu', 'F.Cu', '#b31d33'),
    ('B / In1.Cu', 'In1.Cu', '#087f5b'),
    ('C / In2.Cu', 'In2.Cu', '#a15403'),
    ('D / B.Cu', 'B.Cu', '#2455b5'),
)
LAYER_COLORS = {'#C83434': '#b31d33', '#7FC87F': '#087f5b',
                '#CE7D2C': '#a15403', '#4D7FC4': '#2455b5',
                '#D0D2CD': '#475569', '#888888': '#513f29'}


def art(pcb, temporary, layers, serial):
    path = temporary / f'{serial}.svg'
    subprocess.run(['kicad-cli', 'pcb', 'export', 'svg', '--mode-single',
                    '--fit-page-to-board', '--exclude-drawing-sheet',
                    *(('--sketch-pads-on-fab-layers',) if layers=='F.Fab' else ()),
                    '--layers', layers + ',Edge.Cuts', '-o', str(path), str(pcb)],
                   check=True, stdout=subprocess.DEVNULL)
    svg = path.read_text(encoding='utf-8')
    view = tuple(float(n) for n in ET.fromstring(svg).attrib['viewBox'].split())
    body = re.search(r'<svg\b[^>]*>(.*?)</svg>', svg, re.S)[1]
    body = re.sub(r'<(?:title|desc)>.*?</(?:title|desc)>', '', body, flags=re.S).strip()
    if not body or '<g' not in body:
        raise ValueError(f'Empty plot: {pcb} {layers}')
    for old, new in LAYER_COLORS.items():
        body = body.replace(old, new)
    # Transparent pours make traces easier to read without inventing copper.
    body = re.sub(r'(<path style="fill:#[0-9a-fA-F]{6}; fill-opacity:)1\.0000(; stroke:none;fill-rule:evenodd;)',
                  r'\g<1>0.32\2', body)
    return view, body


def label(x, y, s, size, color='#334155', bold=False):
    return (f'<text x="{x:.2f}" y="{y:.2f}" font-size="{size}" fill="{color}" '
            f'font-weight="{700 if bold else 400}">{escape(s)}</text>')


def render(root, directory, filename, stem, title, temporary, png):
    pcb = root / directory / filename
    board = pcb.read_bytes()
    blob = hashlib.sha1(f'blob {len(board)}\0'.encode() + board).hexdigest()[:7]
    objects = [art(pcb, temporary, layers, i) for i, (_, layers, _) in enumerate(PANELS)]
    x0, y0, w, h = objects[0][0]
    if any(obj[0] != objects[0][0] for obj in objects):
        raise ValueError('Layer export origins or scales differ')
    fab = objects[0][1]
    # The assy layer uses only pad/outline artwork plus all actual track geometries.
    pads = re.sub(r'<path style="[^"]*fill-rule:evenodd;"\s+d="[^"]*"\s*/>', '', objects[1][1])
    assy = Assembly(pcb, fab, pads, objects[0][0])
    objects[0] = (objects[0][0], assy.overlay())
    assy.standalone(root / directory / (stem+'-top-assembly.svg'), title, blob, png)
    mm = 9
    margin, gap, pad, start = 20, 9, 10, 110
    panel_w, panel_h = mm*w+2*pad, mm*h+56
    width = 2*margin + 5*panel_w + 4*gap
    height = start + panel_h + 18
    svg = [
        f'<svg xmlns="http://www.w3.org/2000/svg" width="{width:.2f}" height="{height:.2f}" viewBox="0 0 {width:.2f} {height:.2f}" role="img">',
        f'<title>RP2350ss {escape(title)} layer grid</title>',
        '<desc>Top assembly and four copper layers plotted from the saved KiCad PCB. All in front-view orientation. Not for fabrication.</desc>',
        '<rect width="100%" height="100%" fill="#eef2f7"/>',
        '<g font-family="DejaVu Sans, sans-serif">',
        label(margin, 37, f'RP2350ss  |  {title}', 24, '#0f172a', True),
        label(margin, 59, f'PCB {blob}  /  all panels from the front  /  not for fabrication', 12),
        label(margin, 80, 'Top: four layers overlaid; single layers show pours as saved.', 11),
        f'<path d="M{width-72:.2f} 76h45m-45 -3v6m45 -6v6" fill="none" stroke="#334155"/>',
        label(width-67, 69, '5 mm', 9),
    ]
    for i, ((name, _, color), (_, body)) in enumerate(zip(PANELS, objects)):
        x = margin + i*(panel_w+gap)
        svg += [
            f'<rect x="{x:.2f}" y="{start}" width="{panel_w:.2f}" height="{panel_h:.2f}" rx="8" fill="#fff" stroke="#cbd5e1"/>',
            f'<rect x="{x+pad:.2f}" y="{start+14}" width="8" height="8" rx="2" fill="{color}"/>',
            label(x+pad+14, start+22, name, 13, '#0f172a', True),
            f'<g transform="translate({x+pad:.4f} {start+37}) scale({mm}) translate({-x0} {-y0})">{body}</g>',
        ]
    svg.append('</g></svg>\n')
    output = root / directory / (stem + '-layers-grid.svg')
    output.write_text('\n'.join(svg), encoding='utf-8')
    ET.parse(output)
    if png:
        subprocess.run(['inkscape', str(output), '--export-width=3200',
                        '--export-filename='+str(output.with_suffix('.png'))],
                       check=True, stdout=subprocess.DEVNULL)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--png', action='store_true', help='also export 3200 px PNGs with Inkscape')
    args = parser.parse_args()
    with tempfile.TemporaryDirectory() as tmp:
        for v in VARIANTS:
            render(Path(__file__).resolve().parent, *v, Path(tmp), args.png)


if __name__ == '__main__':
    main()

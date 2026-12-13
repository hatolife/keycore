#!/usr/bin/python3
"""Measure DP/DM through both connector orientations from actual KiCad 9 copper.
The two component spans are pad-centre proxies, not internal bond lengths.
"""
from collections import defaultdict
from heapq import heappop, heappush
from math import dist, ceil
from pathlib import Path
import sys
import pcbnew as p

# JLC04161H-3313, conductor centre-to-centre depths in mm.
F, G, C, D = p.F_Cu, p.In1_Cu, p.In2_Cu, p.B_Cu
z = {F: 0., G: .0175+.0994+.0076}
z[C] = z[G]+.0152+1.265
z[D] = z[C]+z[G]
usb = ('USB_D_P', 'USB_D_N', 'ESD_P', 'ESD_N', 'USB_DP', 'USB_DM')


def xyz(point, layer=F):
    return point.x/1e6, point.y/1e6, z[layer]


def measure(path):
    board = p.LoadBoard(str(path.resolve()))
    plane = [a.GetFilledPolysList(G) for a in board.Zones()
             if a.GetNetname() == 'GND' and a.GetLayer() == G and not a.GetIsRuleArea()]
    assert plane
    graph = defaultdict(list)
    terminals = {}
    points = defaultdict(set)
    vias = []
    geometry = set()
    gaps = defaultdict(float)

    def edge(a, b):
        for u,v in [(a,b),(b,a)]:
            graph[u].append((v, dist(u,v)))

    for t in board.GetTracks():
        n = t.GetNetname()
        if n not in usb:
            continue
        if isinstance(t,p.PCB_VIA):
            vias.append((t.GetPosition(),n))
            continue
        layer = t.GetLayer()
        geometry.add((layer, t.GetWidth()))
        a,b = xyz(t.GetStart(),layer),xyz(t.GetEnd(),layer)
        edge(a,b)
        points[n].update([a,b])
        length = dist(a,b)
        k = ceil(length/.005)
        for j in range(k):
            v = p.VECTOR2I(*(round((a[i]+(b[i]-a[i])*(j+.5)/k)*1e6) for i in (0,1)))
            if not any(poly.Contains(v) for poly in plane):
                gaps[n] += length/k
    for pos,n in vias:
        layers = [xyz(pos,l) for l in z if xyz(pos,l) in points[n]]
        assert len(layers)==2
        edge(*layers)
    for fp in board.GetFootprints():
        for pad in fp.Pads():
            n = pad.GetNetname()
            if n not in points:
                continue
            pt = xyz(pad.GetPosition())
            terminals[fp.GetReference()+'.'+pad.GetNumber()] = pt
            for endpoint in points[n]:
                if endpoint[2]==0 and pad.HitTest(p.VECTOR2I(*[round(1e6*x) for x in endpoint[:2]])):
                    edge(pt,endpoint)

    def shortest(a,b):
        todo = [(0,terminals[a],0)]
        seen = set()
        while todo:
            length,u,vertical = heappop(todo)
            if u==terminals[b]:
                return length-vertical,vertical
            if u in seen:
                continue
            seen.add(u)
            for v,cost in graph[u]:
                if v not in seen:
                    heappush(todo,(length+cost,v,vertical+abs(v[2]-u[2])))
        raise ValueError((a,b))

    if path.resolve() == Path(__file__).resolve().with_name("rp2350ss.kicad_pcb"):
        if geometry != {(F, p.FromMM(.165))}:
            raise ValueError("A2 USB layer or width changed")
    print(path.parent.name, 'vias', len(vias))
    print('path   J1-U5    U5-R     R-U1     Z      PCB   spans   total  (mm)')
    result = []
    for face in 'AB':
        pair = []
        for pin,top,bottom,r,chip in [('6','6','1','R3','52'), ('7','4','3','R4','51')]:
            j='J1.'+face+pin
            first = shortest(j,'U5.'+top)
            second = shortest('U5.'+bottom,r+'.1')
            third = shortest(r+'.2','U1.'+chip)
            links = dist(terminals['U5.'+top],terminals['U5.'+bottom])+dist(terminals[r+'.1'],terminals[r+'.2'])
            horizontal,vertical=map(sum,zip(first,second,third))
            pcb = horizontal+vertical
            pair.append(pcb+links)
            print(face+pin,*(f'{v:7.4f}' for v in [first[0],second[0],third[0],vertical,pcb,links,pcb+links]))
        result.append(pair[0]-pair[1])
        print('D+ minus D-',round(result[-1],4))
    print('L2 ground missing under routed centrelines (mm)',
          {n:round(gaps[n],4) for n in usb}, 'total', round(sum(gaps.values()),4))
    return result, len(vias), sum(gaps.values())


if __name__=='__main__':
    for file in sys.argv[1:] or [Path(__file__).with_name('rp2350ss.kicad_pcb')]:
        measure(Path(file))

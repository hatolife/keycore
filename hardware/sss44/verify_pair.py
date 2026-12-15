#!/usr/bin/env python3
"""Check the assembled SSS44 pair: actual pads, selected bridges and a straight TRRS cable.

Run with KiCad's system Python. This is a DC connectivity model, not a
mechanical tolerance, powered, firmware or signal-integrity test.
"""
import argparse
import csv
from html import escape
from itertools import combinations
from math import hypot
from pathlib import Path
import pcbnew as k

HERE = Path(__file__).resolve().parent
MOD = HERE.parent / "rp2350ss/16mm/rp2350ss-fg-16mm-slim3-fit.kicad_pcb"

def xy(p):
    return p.x / 1e6, p.y / 1e6

def pair_board(board):
    return {f.GetReference(): f for f in board.GetFootprints()}

def eq(a,b):
    return hypot(a[0]-b[0],a[1]-b[1]) < 0.00001

def peg_hit(p, pos):
    """Nominal terminal centre in the actual plated/non-plated drill stadium."""
    cx,cy=xy(p.GetPosition())
    w,h=xy(p.GetDrillSize())
    return h>0 and hypot(max(0,abs(pos[0]-cx)-(w-h)/2),pos[1]-cy) < h/2

class Graph:
    def __init__(self):
        self.p = {}
    def root(self,x):
        if x not in self.p: self.p[x]=x
        if self.p[x]!=x: self.p[x]=self.root(self.p[x])
        return self.p[x]
    def join(self,a,b):
        self.p[self.root(a)]=self.root(b)
    def same(self,a,b):
        return self.root(a)==self.root(b)

def read_contacts(fp):
    names=("Tip","Ring 1","Ring 2","Sleeve")
    ox,oy=xy(fp.GetPosition())
    sections={}
    # Terminal centres relative to the jack shoulder from AVVICON's current
    # and legacy MJ-4PP-9 drawings; flip Y on the rear in carrier coordinates.
    for lot, xs,dy in (("2021",(10.2,6.2,3.2,11.4),2.3),
                       ("legacy",(10.3,6.3,3.3,11.8),2.1)):
        for sign in (1,-1):
            got={}
            for n,x,y in zip(names,xs,(-dy,-dy,-dy,dy)):
                hits=[p for p in fp.Pads() if p.GetNumber() and peg_hit(p,(ox+x,oy+sign*y))]
                assert len(hits)==1,(lot,sign,n,"ambiguous or missed pad")
                got[n]=hits[0].GetNetname()
            if sign in sections: assert sections[sign]==got,(lot,sign,got)
            sections[sign]=got
    return sections

def svg(path, rows):
    body=['<svg xmlns="http://www.w3.org/2000/svg" viewBox="0 0 1450 740" width="1450" height="740">',
          '<rect width="1450" height="740" fill="#f4f7f6"/>']
    def box(x,y,w,h,fill):
        body.append(f'<rect x="{x}" y="{y}" width="{w}" height="{h}" rx="18" fill="{fill}"/>')
    def t(x,y,s,size=22,color="#172e36",weight=500,anchor="start"):
        body.append(f'<text x="{x}" y="{y}" font-family="DejaVu Sans" font-size="{size}" fill="{color}" font-weight="{weight}" text-anchor="{anchor}">{escape(s)}</text>')
    def line(x,y,u,v,color,dash=""):
        body.append(f'<line x1="{x}" y1="{y}" x2="{u}" y2="{v}" stroke="{color}" stroke-width="4" {dash}/>')
    t(48,69,"SSS44  |  Combined left + right circuit",40,weight=700)
    t(49,108,"Straight-through TRRS  ·  continuity check from KiCad PCB and physical contact positions",20,"#416168")
    box(45,151,510,485,"#e2eeeb");box(895,151,510,485,"#e2eeeb")
    t(73,200,"LEFT  ·  Front / desk side",26,weight=700)
    t(923,200,"RIGHT  ·  Rear / desk side",26,weight=700)
    t(73,233,"USB host  ·  close JP1 + JP2 only",20)
    t(923,233,"Child  ·  close JP3 + JP4 only",20)
    t(725,208,"TRRS CABLE",21,weight=700,anchor="middle")
    for i,(ct,l,r,expected) in enumerate(rows):
        color=("#b54639","#246eaf","#76888c","#227260")[i]
        y=299+77*i
        line(461,y,989,y,color,'stroke-dasharray="8 9"' if i==2 else "")
        box(646,y-23,158,43,"#f4f7f6")
        t(725,y+7,ct,21,color,700,"middle")
        t(73,y+7,l,19,color,700)
        t(1014,y+7,r,19,color,700)
    t(73,603,"USB-C → D1 → 5V_SYS",20,"#943827",700)
    t(923,603,"5V_SYS → U4 → 3.3 V  ·  no USB supply",18,"#943827",700)
    t(48,684,"PASS  |  Power, DATA and GND separate  ·  Ring 2 isolated  ·  13/13 module contacts per half",22,weight=700)
    t(48,715,"CAD only. Check the actual cable and assembled halves unpowered. Never close both jumper pairs.",18,"#416168")
    body.append("</svg>")
    path.write_text("\n".join(body)+"\n")

def main():
    p=argparse.ArgumentParser(description=__doc__)
    p.add_argument("--carrier",type=Path,default=HERE/"sss44.kicad_pcb")
    p.add_argument("--module",type=Path,default=MOD)
    p.add_argument("--svg",type=Path)
    a=p.parse_args()
    carrier=k.LoadBoard(str(a.carrier));module=k.LoadBoard(str(a.module))
    cf,mf=pair_board(carrier),pair_board(module)
    cm=cf["U1"]
    module_origin=(57.4,50.)
    ox,oy=xy(cm.GetPosition())
    name_at={}
    pins={}
    def n(side,net): return side,"carrier",net
    def m(side,net): return side,"module",net
    # Compute each socket landing from the actual RP2350SS hole centres.
    # Independent of the duplicated pad names: search by physical coordinates first.
    interface=list(csv.DictReader((HERE/"interface.csv").open()))
    assert len(interface)==26
    for side in ("L","R"):
        seen=set()
        for row in interface:
            if row["SSS44 reference use"]=="Reserved / NC": continue
            mp=next(p for p in mf[row["Module header"]].Pads() if p.GetNumber()==row["Module pin"])
            x,y=xy(mp.GetPosition())
            x-=module_origin[0];y-=module_origin[1]
            assert y < 33.13 and mp.GetNetname()==row["Module net"]
            target=(ox+x,oy+y) if side=="L" else (ox-2.54-x,oy+1.27+y)
            landing=[q for q in cm.Pads() if eq(xy(q.GetPosition()),target)]
            assert len(landing)==1 and landing[0].GetNumber()==row["Carrier pad"] and landing[0].GetNetname()
            name_at[side,mp.GetNetname()]=landing[0].GetNetname()
            pins[side,mp.GetNetname()]=f'{row["Module header"]}.{row["Module pin"]}'
            seen.add(mp.GetNetname())
        assert seen=={"GP23","GP22","GP18","GP15","GP24","GP4","GP3","GP2","GP29","GP0","GP10","5V_SYS","GND"}
        # D1 is directional and is NOT contracted to the 5 V cable net.
        assert {q.GetNumber():q.GetNetname() for q in mf["D1"].Pads()}=={"1":"5V_SYS","2":"USB_VBUS"}
        assert {q.GetNumber():q.GetNetname() for q in mf["U4"].Pads()}["1"]=="5V_SYS"
        assert {q.GetNumber():q.GetNetname() for q in mf["U1"].Pads()}["14"]=="GP10"
    contacts=read_contacts(cf["J1"])
    bridges={i:tuple(q.GetNetname() for q in cf[f"JP{i}"].Pads()) for i in range(1,5)}
    for i,v in bridges.items(): assert len(v)==2 and all(v),(i,v)
    def combined(close):
        g=Graph()
        for (side,mp),cp in name_at.items(): g.join(m(side,mp),n(side,cp))
        for side,selected in close.items():
            for ref in selected:
                a,b=bridges[ref]
                g.join(n(side,a),n(side,b))
        for ct in contacts[1]:
            g.join(n("L",contacts[1][ct]),n("R",contacts[-1][ct]))
        return g
    good={"L":(1,2),"R":(3,4)}
    graph=combined(good)
    roles={"Tip":"5V_SYS","Ring 1":"GP10","Ring 2":None,"Sleeve":"GND"}
    rows=[]
    for ct,net in roles.items():
        endpoint=n("L",contacts[1][ct])
        for side in ("L","R"):
            matches=[mp for (s,mp) in name_at if s==side and graph.same(endpoint,m(side,mp))]
            assert matches==([net] if net else []),(ct,side,matches)
        title=lambda side: f"{pins[side,net]}  {net}" if net else "NC, no module connection"
        if ct=="Tip": l,r=title("L")+"  → JP1","JP3 →  "+title("R")
        elif ct=="Sleeve": l,r=title("L")+"  — JP2","JP4 —  "+title("R")
        else: l,r=title("L"),title("R")
        rows.append((ct,l,r,net))
    assert all(not graph.same(n("L",contacts[1][x]),n("L",contacts[1][y])) for x,y in combinations(roles,2))
    # Choosing the wrong pair on just one half *reverses* the other half's
    # supply (no ideal-wire short unless the grounds are also joined).
    for close in ({"L":(3,4),"R":(3,4)},{"L":(1,2),"R":(1,2)}):
        fail=combined(close)
        assert fail.same(m("L","5V_SYS"),m("R","GND")),close
        assert fail.same(m("L","GND"),m("R","5V_SYS")),close
        assert not fail.same(m("L","5V_SYS"),m("L","GND")),close
        fail.join(m("L","GND"),m("R","GND"))
        assert fail.same(m("L","5V_SYS"),m("L","GND")),close
    for close in ({"L":(1,2,3,4),"R":(3,4)},{"L":(1,2),"R":(1,2,3,4)}):
        fail=combined(close)
        assert fail.same(m("L","5V_SYS"),m("L","GND")),close
    print("PASS: 13/13 module lands per side; left Front JP1+JP2, right Rear JP3+JP4.")
    for ct,l,r,_ in rows:print(f"{l} — {ct} — {r}")
    print("PASS: all four cable conductor groups isolated; one wrong pair reverses polarity; both pairs on a half short VCC to GND.")
    if a.svg: svg(a.svg,rows)

if __name__=="__main__":
    main()

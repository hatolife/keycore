#!/usr/bin/python3
"""KiCad 9 の pcbnew と CLI で製造前の論理・配線検査を行う。原本は変更しない。"""
from collections import Counter
import csv
from pathlib import Path
import subprocess
import tempfile
import xml.etree.ElementTree as ET

import pcbnew as pcb

BASE = Path(__file__).resolve().parent
CUT = 35.67
STEM = BASE / "rp2350ss"
HEADERS = {
    "J2": "GP0 GP1 GP2 GP3 GP4 3V3 GND GP5 GP6 GP7 GP8 GP9 GP10 GP11 GP12 GP13",
    "J3": "5V_SYS GP29 GP28 GP27 GP26 GP24 GP23 GND GP22 GP19 GP18 GND GP15 GP14 GND 3V3",
}


def require(ok, reason):
    if not ok:
        raise ValueError(reason)


def check_schematic(folder):
    sch = STEM.with_suffix(".kicad_sch")
    board = STEM.with_suffix(".kicad_pcb")
    for cmd, source in [(["sch", "erc"], sch),
                        (["pcb", "drc", "--schematic-parity", "--all-track-errors"], board)]:
        report = folder / (cmd[1] + ".txt")
        result = subprocess.run(["kicad-cli", *cmd, "--exit-code-violations", "-o", report, source], capture_output=True)
        if result.returncode:
            raise ValueError(report.read_text() if report.exists() else result.stderr.decode())
    net = folder / "nets.xml"
    subprocess.run(["kicad-cli", "sch", "export", "netlist", "--format", "kicadxml", "-o", net, sch], check=True)
    design = ET.parse(net)
    names = {(pin.get("ref"), pin.get("pin")): n.get("name")
             for n in design.findall(".//nets/net") for pin in n.findall("node")}
    require(len(names) == 254, "回路図の端子数が不一致")
    return names


def check_assignment(b, names):
    parts = {f.GetReference(): f for f in b.GetFootprints()}
    pads = {(r, p.GetNumber()): p.GetNetname() for r, f in parts.items() for p in f.Pads() if p.GetNumber()}
    require(pads == names, "回路図・基板の端子割り当てが不一致")
    for ref, row in HEADERS.items():
        for i, expected in enumerate(row.split(), 1):
            require(pads[ref, str(i)] == expected, f"{ref}.{i}")
    for net, expected in {
        "SE_ENA": ["U1.27", "R17.2", "U3.11"],
        "SE_VCC": ["U3.15", "U3.18", "C20.1", "C21.1"],
        "SE_SDA": ["U1.32", "U3.9", "R12.2"],
        "SE_SCL": ["U1.33", "U3.10", "R13.2"],
        "QSPI_SS": ["U1.60", "U2.1", "R11.2", "R7.1"],
    }.items():
        require({r+"."+i for (r,i), n in pads.items() if n == net} == set(expected), net)
    for ref in ("R11","R17"):
        part = parts[ref]
        require(part.GetValue() == "10k" and pads[ref, "1"] == "3V3", ref)
        require(not (part.GetAttributes() & (pcb.FP_DNP | pcb.FP_EXCLUDE_FROM_BOM | pcb.FP_EXCLUDE_FROM_POS_FILES)), ref)
    require(pads["U3","12"] == "3V3" and pads["U3","14"] == "GND", "SE power")
    require(b.GetCopperLayerCount() == 4, "layer count")
    require(all(f.GetLayer() == pcb.F_Cu for f in parts.values()), "back-side assembly")
    print("BOM / netlist:",len(parts),"footprints,",len(names),"assigned pins,",
          len({n for n in names.values() if not n.startswith("unconnected-")}),"nets")


def check_layout(b):
    require(b.GetDesignSettings().GetBoardThickness() == pcb.FromMM(1.6), "PCB thickness")
    with (BASE / "bom.csv").open(encoding="utf-8", newline="") as src:
        rows = list(csv.reader(src))[1:]
    expected = []
    pads = []
    edge = next(d for d in b.GetDrawings() if d.GetLayer() == pcb.Edge_Cuts)
    for f in b.GetFootprints():
        ref = f.GetReference()
        pads.extend(pad for pad in f.Pads() if pad.IsOnLayer(pcb.F_Cu))
        fit = "PCB only" if f.GetAttributes() & pcb.FP_EXCLUDE_FROM_BOM else "Front"
        section = "Tail" if f.GetPosition().y - edge.GetStartY() > pcb.FromMM(CUT) else "Core"
        expected.append([ref, f.GetValue(), str(f.GetFPID().GetLibItemName()), fit, section])
        if ref in HEADERS:
            for pad in f.Pads():
                require(pad.GetPosition().y - edge.GetStartY() ==
                        pcb.FromMM(9 + 2.54 * (int(pad.GetNumber()) - 1)), ref + " pitch")
                require(pad.GetDrillSize().x == pcb.FromMM(1) and
                        pad.GetSize().x == pcb.FromMM(1.6), ref + " pad")
    require(sorted(rows) == sorted(expected), "bom.csv")
    vias = [t for t in b.GetTracks() if isinstance(t, pcb.PCB_VIA)]
    for via in vias:
        require(via.GetViaType() == pcb.VIATYPE_THROUGH and
                via.GetDrillValue() == pcb.FromMM(.2) and
                via.GetWidth(pcb.F_Cu) == pcb.FromMM(.45), "via geometry")
        shape = via.GetEffectiveShape(pcb.F_Cu)
        for pad in pads:
            require(not pad.GetEffectiveShape(pcb.F_Cu).Collide(shape, 0),
                    "via on pad " + pad.GetParentFootprint().GetReference() + "." + pad.GetNumber())
    print(len(vias), "through vias, no via overlap with front copper pads")


def check_copper(b, stage, expected_gpio):
    pcb.ZONE_FILLER(b).Fill(b.Zones())
    b.BuildConnectivity()
    conn = b.GetConnectivity()
    unconnected = conn.GetUnconnectedCount(False)
    require(unconnected == 0, f"{stage}: {unconnected} unconnected")
    headers = [p for f in b.GetFootprints() if f.GetReference() in HEADERS for p in f.Pads()]
    ngpio = sum(p.GetNetname().startswith("GP") for p in headers)
    require(ngpio == expected_gpio, f"{stage}: {ngpio} GPIO")
    print(stage, len(headers), "terminals,", ngpio, "GPIO, no missing connections")


def trim(b):
    # 各層に残るスタブを維持し、切断そのものによる電源や信号の分断を検出する。
    outline, = [d for d in b.GetDrawings() if d.GetLayer() == pcb.Edge_Cuts]
    edge = outline.GetStartY() + pcb.FromMM(CUT)
    require(outline.GetEndY()-outline.GetStartY() == pcb.FromMM(48.4), "outline length")
    require(outline.GetEndX()-outline.GetStartX() == pcb.FromMM(14.8), "outline width")
    outline.SetEndY(edge)
    removed = set()
    for f in list(b.GetFootprints()):
        ref = f.GetReference()
        if ref in HEADERS:
            for p in list(f.Pads())[::-1]:
                if p.GetPosition().y > edge:
                    f.RemoveNative(p)
        elif f.GetPosition().y > edge:
            removed.add(ref)
            b.RemoveNative(f)
        else:
            require(f.GetBoundingBox(False,False).GetBottom() < edge, ref+" crosses cut")
    require(removed == set("SW1 SW2 R15 TP1 TP2 TP3 TP4 TP5 TP7".split()), str(removed))
    for zone in list(b.Zones()):
        if zone.GetBoundingBox().GetTop() > edge:
            b.RemoveNative(zone)
        else:
            require(zone.GetBoundingBox().GetBottom() < edge, "zone crosses cut")
    cuts = Counter()
    for t in list(b.GetTracks()):
        if isinstance(t, pcb.PCB_VIA):
            require(abs(t.GetStartY()-edge) > t.GetWidth(pcb.F_Cu)//2, "via on cut")
        a, z = t.GetStart(), t.GetEnd()
        if min(a.y,z.y) >= edge:
            b.RemoveNative(t)
        elif max(a.y,z.y) > edge:
            cuts[t.GetNetname()] += 1
            x = a.x + round((z.x-a.x)*(edge-a.y)/(z.y-a.y))
            (t.SetEnd if z.y > edge else t.SetStart)(pcb.VECTOR2I(x, edge))
    require(cuts == Counter("GND GND 5V_SYS 3V3 GP9 GP10 GP11 GP12 GP13 GP14 GP15 SWCLK SWDIO RUN USB_BOOT".split()), str(cuts))
    print("Cut traces:", sum(cuts.values()), "across", len(cuts), "nets")


if __name__ == "__main__":
    with tempfile.TemporaryDirectory() as tmp:
        schematic = check_schematic(Path(tmp))
        board = pcb.LoadBoard(str(STEM.with_suffix(".kicad_pcb")))
        check_assignment(board, schematic)
        check_layout(board)
        check_copper(board, "Full", 25)
        trim(board)
        check_copper(board, "Trimmed", 18)
    from runpy import run_path
    measure = run_path(str(BASE / "usb_paths.py"))["measure"]
    skew, vias, missing = measure(STEM.with_suffix(".kicad_pcb"))
    require(max(map(abs, skew)) <= .01, "A2 USB geometry has changed")
    require(not vias and not missing, "USB vias or gaps in L2 reference")

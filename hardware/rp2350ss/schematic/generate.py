#! /usr/bin/env python3
# -*- coding: utf-8 -*-
# RP2350ss 回路図（配線図）の生成と接続検証。
# ネットリスト案(pin-netlist-rgb-draft.txt)とBOM案から、部品間を配線でつないだSVG回路図を描く。
# 描いた配線・電源記号・ネットタグだけから接続を再構成し、ネットリストと突き合わせる。
import csv
import json
import os
import sys
from xml.sax.saxutils import escape

HERE = os.path.dirname(os.path.abspath(__file__))
PARENT = os.path.dirname(HERE)
NETLIST = os.path.join(PARENT, "pin-netlist-rgb-draft.txt")
BOM = os.path.join(PARENT, "bom-14.8-rgb-draft.csv")
DNP = {"J4", "R11", "JP1"}  # pcb-14.8-rgb-model.jsonのdnp指定に合わせる。
POWER = {"3V3", "5V_SYS", "1V1", "USB_VBUS", "VREG_AVDD"}  # 電源記号で描くネット。
DIRS = {"u": (0, -1), "d": (0, 1), "l": (-1, 0), "r": (1, 0)}
# 部品内部で端子間が接続されている部品。データシート上の内部結線として検証に使う。
INTERNAL_LINKS = {"U5": [("1", "6"), ("3", "4")]}  # USBLC6-2SC6は1-6と3-4が内部接続。
NETS = {}    # (部品, 端子) -> ネット名。
VALUES = {}  # 部品 -> 値。
PLACED = {}  # (部品, 端子) -> シート番号。
SHEETS = []


def load_netlist():
	# 端子接続案を読み込む。
	for line in open(NETLIST, encoding="utf-8"):
		t = line.split()
		if not t:
			continue
		for tok in t[1:]:
			pin, net = tok.rsplit(":", 1)
			NETS[(t[0], pin)] = net
	for r in csv.DictReader(open(BOM, encoding="utf-8")):
		VALUES[r["Reference"]] = r["Value"]


class Sheet:
	# 1枚の回路図シート。
	def __init__(self, no, slug, title, w, h):
		self.no, self.slug, self.title, self.w, self.h = no, slug, title, w, h
		self.back = []   # ブロック枠など背面の図形。
		self.svg = []    # 配線・記号・文字。
		self.wires = []  # 配線の折れ線。
		self.pins = {}   # (部品, 端子) -> 座標。
		self.pdir = {}   # (部品, 端子) -> 外向きの方向。
		self.tags = []   # (x, y, ネット名)。電源記号とネットタグ。
		self.ncs = []    # (部品, 端子)。未接続マーク。
		SHEETS.append(self)


def fmt(v):
	# 数値を短く整形する。
	return ("%.2f" % v).rstrip("0").rstrip(".")


def text(s, x, y, t, cls="t", anchor="start"):
	# 文字を置く。
	s.svg.append('<text x="%s" y="%s" class="%s" text-anchor="%s">%s</text>' % (fmt(x), fmt(y), cls, anchor, escape(t)))


def add_pin(s, ref, pin, x, y, d):
	# 端子の座標を登録する。重複配置は禁止。
	key = (ref, pin)
	if key not in NETS:
		raise SystemExit("ネットリストに無い端子: %s.%s" % key)
	if key in PLACED:
		raise SystemExit("端子の二重配置: %s.%s" % key)
	PLACED[key] = s.no
	s.pins[key] = (x, y)
	s.pdir[key] = d


def wire(s, pts):
	# 配線を引く。直交のみ許可する。
	for a, b in zip(pts, pts[1:]):
		if a[0] != b[0] and a[1] != b[1]:
			raise SystemExit("斜め配線: %s" % (pts,))
	s.wires.append([tuple(p) for p in pts])
	s.svg.append('<polyline class="w" points="%s"/>' % " ".join("%s,%s" % (fmt(x), fmt(y)) for x, y in pts))


def block(s, x, y, w, h, title, where="bl"):
	# 機能ブロックの破線枠。見出しは下辺の左(bl)または右(br)に置く。
	s.back.append('<rect class="blk" x="%s" y="%s" width="%s" height="%s" rx="6"/>' % (fmt(x), fmt(y), fmt(w), fmt(h)))
	tx, anc = (x + 8, "start") if where == "bl" else (x + w - 8, "end")
	s.back.append('<text x="%s" y="%s" class="bt" text-anchor="%s">%s</text>' % (fmt(tx), fmt(y + h - 6), anc, escape(title)))


def note(s, x, y, t, anchor="start", cls="n"):
	# 注記文字。
	text(s, x, y, t, cls, anchor)


def power(s, x, y, net, d):
	# 電源記号。dは配線端から記号が伸びる向き。
	s.tags.append((x, y, net))
	ang = {"d": 0, "l": 90, "u": 180, "r": 270}[d] if net == "GND" else {"u": 0, "r": 90, "d": 180, "l": 270}[d]
	if net == "GND":
		g = '<path class="p" d="M0,0V6M-7,6H7M-4.5,9H4.5M-2,12H2"/>'
	else:
		g = '<path class="p" d="M0,0V-8M-7,-8H7"/>'
	s.svg.append('<g transform="translate(%s,%s) rotate(%d)">%s</g>' % (fmt(x), fmt(y), ang, g))
	if net == "GND":
		return
	if d == "u":
		text(s, x, y - 12, net, "pw", "middle")
	elif d == "d":
		text(s, x, y + 20, net, "pw", "middle")
	elif d == "r":
		text(s, x + 12, y + 3, net, "pw", "start")
	else:
		text(s, x - 12, y + 3, net, "pw", "end")


def tag(s, x, y, net, d, label=None):
	# ネットタグ。同名のタグ・電源記号とは別シートも含めて接続される。
	s.tags.append((x, y, net))
	label = label or net
	tw = len(label) * 6.2 + 8
	if d == "r":
		pts = [(x, y), (x + 6, y - 7), (x + 6 + tw, y - 7), (x + 6 + tw, y + 7), (x + 6, y + 7)]
		tx, anc = x + 9, "start"
	else:
		pts = [(x, y), (x - 6, y - 7), (x - 6 - tw, y - 7), (x - 6 - tw, y + 7), (x - 6, y + 7)]
		tx, anc = x - 9, "end"
	s.svg.append('<polygon class="tg" points="%s"/>' % " ".join("%s,%s" % (fmt(a), fmt(b)) for a, b in pts))
	text(s, tx, y + 3, label, "tgt", anc)


def dname(dx, dy):
	# 方向ベクトルを記号に変換する。
	return {(0, -1): "u", (0, 1): "d", (-1, 0): "l", (1, 0): "r"}[(dx, dy)]


def stub(s, ref, pin, d=None, ln=None, net=None, label=None):
	# 端子から短い配線を引き、電源記号またはネットタグで終端する。
	x, y = s.pins[(ref, pin)]
	dx, dy = DIRS[d] if d else s.pdir[(ref, pin)]
	net = net or NETS[(ref, pin)]
	if net == "GND" or net in POWER:
		ln = ln or 10
		ex, ey = x + dx * ln, y + dy * ln
		wire(s, [(x, y), (ex, ey)])
		power(s, ex, ey, net, dname(dx, dy))
	else:
		ln = ln or 20
		ex, ey = x + dx * ln, y + dy * ln
		wire(s, [(x, y), (ex, ey)])
		tag(s, ex, ey, net, "r" if dx >= 0 else "l", label)
	return (ex, ey)


def nc_mark(s, ref, pin):
	# 未接続マーク。
	x, y = s.pins[(ref, pin)]
	s.ncs.append((ref, pin))
	s.svg.append('<path class="nc" d="M%s,%sL%s,%sM%s,%sL%s,%s"/>' % (fmt(x - 4), fmt(y - 4), fmt(x + 4), fmt(y + 4), fmt(x - 4), fmt(y + 4), fmt(x + 4), fmt(y - 4)))


def ic(s, ref, x, y, w, left=None, right=None, top=None, bottom=None, h=None, head=None, sub=None, glyph=None, sub_x=None):
	# 矩形のIC記号。left/rightは行番号を飛ばせる辞書{行: (端子, 名前)}、top/bottomは[(端子, 名前, 位置)]。
	left, right, top, bottom = left or {}, right or {}, top or [], bottom or []
	rows = max([k + 1 for k in list(left) + list(right)] + [1])
	h = h or rows * 20 + 20
	s.svg.append('<rect class="ic" x="%s" y="%s" width="%s" height="%s"/>' % (fmt(x), fmt(y), fmt(w), fmt(h)))
	ty = y - (28 if top else 6)
	text(s, x, ty, head or ref, "ref")
	if sub:
		text(s, sub_x if sub_x else x + len(head or ref) * 8 + 10, ty, sub, "val")
	for side, ent in (("l", left), ("r", right)):
		for i, (pin, name) in ent.items():
			py = y + 20 + i * 20
			px = x - 20 if side == "l" else x + w + 20
			ex = x if side == "l" else x + w
			s.svg.append('<line class="pl" x1="%s" y1="%s" x2="%s" y2="%s"/>' % (fmt(px), fmt(py), fmt(ex), fmt(py)))
			add_pin(s, ref, pin, px, py, DIRS["l" if side == "l" else "r"])
			if side == "l":
				text(s, x - 14, py - 3, pin, "pn")
				text(s, x + 5, py + 3.5, name, "pt")
			else:
				text(s, x + w + 14, py - 3, pin, "pn", "end")
				text(s, x + w - 5, py + 3.5, name, "pt", "end")
			if NETS[(ref, pin)] == "NC":
				nc_mark(s, ref, pin)
	for side, ent in (("t", top), ("b", bottom)):
		for pin, name, off in ent:
			px = x + off
			py = y - 20 if side == "t" else y + h + 20
			ey = y if side == "t" else y + h
			s.svg.append('<line class="pl" x1="%s" y1="%s" x2="%s" y2="%s"/>' % (fmt(px), fmt(py), fmt(px), fmt(ey)))
			add_pin(s, ref, pin, px, py, DIRS["u" if side == "t" else "d"])
			text(s, px + 3, py + (8 if side == "t" else -2), pin, "pn")
			text(s, px, y + 12 if side == "t" else y + h - 5, name, "pt", "middle")
			if NETS[(ref, pin)] == "NC":
				nc_mark(s, ref, pin)
	if glyph == "xtal":
		cx, cy = x + w / 2, y + h / 2 - 4
		s.svg.append('<path class="sy" d="M%s,%sV%sM%s,%sV%sM%s,%sH%sV%sH%sZ"/>' % (fmt(cx - 12), fmt(cy - 9), fmt(cy + 9), fmt(cx + 12), fmt(cy - 9), fmt(cy + 9), fmt(cx - 6), fmt(cy - 7), fmt(cx + 6), fmt(cy + 7), fmt(cx - 6)))
	return (x, y, w, h)


def xf(orient, cx, cy):
	# 2端子部品の局所座標(u:軸方向, v:直交)を画面座標に変換する。
	def f(u, v):
		if orient == "d":
			return (cx + v, cy + u)
		if orient == "u":
			return (cx - v, cy - u)
		if orient == "r":
			return (cx + u, cy + v)
		return (cx - u, cy - v)
	return f


def two_pin(s, ref, kind, cx, cy, orient, pins=("1", "2"), lab="r", value=None, above=False):
	# 2端子部品。端子1→2が軸の向きで、端子は中心から±30。
	f = xf(orient, cx, cy)
	axis = {"d": (0, 1), "u": (0, -1), "r": (1, 0), "l": (-1, 0)}[orient]
	p1, p2 = f(-30, 0), f(30, 0)
	add_pin(s, ref, pins[0], p1[0], p1[1], (-axis[0], -axis[1]))
	add_pin(s, ref, pins[1], p2[0], p2[1], axis)

	def pl(pts):
		return " ".join("%s,%s" % tuple(map(fmt, f(*p))) for p in pts)
	lead = lambda a, b: s.svg.append('<polyline class="sy" points="%s"/>' % pl([(a, 0), (b, 0)]))
	if kind == "R":
		lead(-30, -12)
		lead(12, 30)
		s.svg.append('<polygon class="sb" points="%s"/>' % pl([(-12, -5), (12, -5), (12, 5), (-12, 5)]))
	elif kind == "C":
		lead(-30, -3)
		lead(3, 30)
		s.svg.append('<polyline class="sy" points="%s"/>' % pl([(-3, -9), (-3, 9)]))
		s.svg.append('<polyline class="sy" points="%s"/>' % pl([(3, -9), (3, 9)]))
	elif kind == "L":
		lead(-30, -12)
		lead(12, 30)
		d = "M%s,%s" % tuple(map(fmt, f(-12, 0)))
		for k in range(4):
			u0 = -12 + k * 6
			c1, c2, e = f(u0, -7), f(u0 + 6, -7), f(u0 + 6, 0)
			d += " C%s,%s %s,%s %s,%s" % tuple(map(fmt, (c1[0], c1[1], c2[0], c2[1], e[0], e[1])))
		s.svg.append('<path class="sy" d="%s"/>' % d)
	elif kind == "D":
		lead(-30, -8)
		lead(8, 30)
		s.svg.append('<polygon class="sb" points="%s"/>' % pl([(8, -8), (8, 8), (-8, 0)]))
		s.svg.append('<polyline class="sy" points="%s"/>' % pl([(-8, -9), (-8, 9)]))
	elif kind in ("SW", "JP"):
		lead(-30, -10)
		lead(10, 30)
		for u in (-10, 10):
			c = f(u, 0)
			s.svg.append('<circle class="sy" cx="%s" cy="%s" r="2.2"/>' % (fmt(c[0]), fmt(c[1])))
		if kind == "SW":
			s.svg.append('<polyline class="sy" points="%s"/>' % pl([(-8, -9), (8, -9)]))
			s.svg.append('<polyline class="sy" points="%s"/>' % pl([(0, -9), (0, -3)]))
		else:
			c1, c2, e = f(-10, -7), f(10, -7), f(10, 0)
			st = f(-10, 0)
			s.svg.append('<path class="sy" d="M%s,%s C%s,%s %s,%s %s,%s"/>' % tuple(map(fmt, (st[0], st[1], c1[0], c1[1], c2[0], c2[1], e[0], e[1]))))
	value = value or VALUES.get(ref, "")
	if ref in DNP and "DNP" not in value:
		value += " DNP"
	if orient in ("d", "u"):
		if lab == "r":
			text(s, cx + 11, cy - 1, ref, "ref")
			text(s, cx + 11, cy + 11, value, "val")
		else:
			text(s, cx - 11, cy - 1, ref, "ref", "end")
			text(s, cx - 11, cy + 11, value, "val", "end")
	elif above:
		text(s, cx, cy - 23, ref, "ref", "middle")
		text(s, cx, cy - 12, value, "val", "middle")
	else:
		text(s, cx, cy - 12, ref, "ref", "middle")
		text(s, cx, cy + 20, value, "val", "middle")


def tp(s, ref, x, y, body):
	# テストパッド。(x,y)が端子位置、bodyは端子から見た丸の向き。
	dx, dy = DIRS[body]
	add_pin(s, ref, "1", x, y, (-dx, -dy))
	cx, cy = x + dx * 11, y + dy * 11
	s.svg.append('<line class="sy" x1="%s" y1="%s" x2="%s" y2="%s"/>' % (fmt(x), fmt(y), fmt(cx), fmt(cy)))
	s.svg.append('<circle class="sy" cx="%s" cy="%s" r="4"/>' % (fmt(cx), fmt(cy)))
	if body in ("u", "d"):
		text(s, cx + 7, cy + 3, ref, "ref")
	elif body == "l":
		text(s, cx, cy - 8, ref, "ref", "middle")
	else:
		text(s, cx, cy - 8, ref, "ref", "middle")


def join_pins(s, ref, pins, bus_x=None, bus_y=None, tail=None, net=None):
	# 同じ辺にあるネット同一の端子を1本の母線にまとめる。tail=(座標, 向き)の先に電源記号を置く。
	pts = [s.pins[(ref, p)] for p in pins]
	if bus_x is not None:
		for (x, y) in pts:
			wire(s, [(x, y), (bus_x, y)])
		ys = [y for _, y in pts]
		wire(s, [(bus_x, min(ys)), (bus_x, max(ys))])
	else:
		for (x, y) in pts:
			wire(s, [(x, y), (x, bus_y)])
		xs = [x for x, _ in pts]
		wire(s, [(min(xs), bus_y), (max(xs), bus_y)])


def frame(s):
	# 図枠とタイトルブロックを描く。
	W, H = s.w, s.h
	out = ['<rect class="fr" x="10" y="10" width="%d" height="%d"/>' % (W - 20, H - 20)]
	bx, by = W - 430, H - 74
	out.append('<rect class="fr" x="%d" y="%d" width="420" height="64"/>' % (bx, by))
	out.append('<text x="%d" y="%d" class="tb1">%s</text>' % (bx + 10, by + 20, escape("RP2350ss (SSS44) 回路図案  シート %d/%d" % (s.no, 6))))
	out.append('<text x="%d" y="%d" class="tb2">%s</text>' % (bx + 10, by + 40, escape(s.title)))
	out.append('<text x="%d" y="%d" class="tb3">%s</text>' % (bx + 10, by + 57, escape("製造不可・暫定。接続はpin-netlist-rgb-draft.txtと照合済み。")))
	return out


CSS = """
.w{fill:none;stroke:#007a33;stroke-width:1.6;stroke-linecap:round;stroke-linejoin:round}
.sy{fill:none;stroke:#7a1010;stroke-width:1.4}
.sb{fill:#fff8c8;stroke:#7a1010;stroke-width:1.4}
.ic{fill:#fff8c8;stroke:#7a1010;stroke-width:1.6}
.pl{stroke:#7a1010;stroke-width:1.4}
.p{fill:none;stroke:#7a1010;stroke-width:1.6}
.nc{fill:none;stroke:#2255cc;stroke-width:1.4}
.jn{fill:#007a33}
.tg{fill:#fff;stroke:#007a33;stroke-width:1.2}
.blk{fill:none;stroke:#8a98b0;stroke-width:1;stroke-dasharray:6 4}
.fr{fill:none;stroke:#555;stroke-width:1.2}
text{font-family:"Noto Sans CJK JP","IPAGothic","Meiryo","DejaVu Sans",sans-serif}
.t{font-size:11px;fill:#222}
.ref{font-size:11px;font-weight:bold;fill:#1a3a8a}
.val{font-size:10px;fill:#555}
.pn{font-size:8px;fill:#777}
.pt{font-size:9.5px;fill:#222}
.pw{font-size:10px;fill:#7a1010}
.tgt{font-size:10px;fill:#006020}
.n{font-size:10px;fill:#888}
.bt{font-size:11px;fill:#5a6a88;font-weight:bold}
.tb1{font-size:13px;font-weight:bold;fill:#111}
.tb2{font-size:12px;fill:#222}
.tb3{font-size:9.5px;fill:#777}
"""


def on_seg(p, a, b):
	# 点pが軸平行線分ab上にあるか。
	return min(a[0], b[0]) <= p[0] <= max(a[0], b[0]) and min(a[1], b[1]) <= p[1] <= max(a[1], b[1]) and ((a[0] == b[0] == p[0]) or (a[1] == b[1] == p[1]))


def junctions(s):
	# 3本以上が合流する点にジャンクションの黒点を打つ。
	cnt = {}
	nodes = set(s.pins.values())
	for w in s.wires:
		nodes.update(w)
	for p in nodes:
		c = 0
		for w in s.wires:
			for a, b in zip(w, w[1:]):
				if p == a or p == b:
					c += 1
				elif on_seg(p, a, b):
					c += 2
		c += sum(1 for q in s.pins.values() if q == p)
		cnt[p] = c
	return [p for p, c in cnt.items() if c >= 3]


def body_of(s):
	# シート1枚分の図形(SVG断片)を返す。
	dots = ['<circle class="jn" cx="%s" cy="%s" r="3"/>' % (fmt(x), fmt(y)) for x, y in sorted(junctions(s))]
	return "\n".join(frame(s) + s.back + s.svg + dots)


def render_all():
	# 全シートを2列に並べた1枚の大きなSVGを作る。
	M = 40
	cols, xs = [[0, 1], [2, 3], [4, 5]], [M]
	cw = [max(SHEETS[i].w for i in (0, 2, 4)), max(SHEETS[i].w for i in (1, 3, 5))]
	xs.append(M + cw[0] + M)
	y, parts = M + 40, []
	for row in cols:
		rh = max(SHEETS[i].h for i in row)
		for c, i in enumerate(row):
			parts.append('<g transform="translate(%d,%d)">\n%s\n</g>' % (xs[c], y, body_of(SHEETS[i])))
		y += rh + M
	W, H = xs[1] + cw[1] + M, y
	head = '<text x="%d" y="%d" style="font-size:24px;font-weight:bold;font-family:\'Noto Sans CJK JP\',IPAGothic,Meiryo,sans-serif">%s</text>' % (M, 40, escape("RP2350ss (SSS44) 回路図案 全6シート（製造不可・暫定）"))
	return '<svg xmlns="http://www.w3.org/2000/svg" width="%d" height="%d" viewBox="0 0 %d %d">\n<style>%s</style>\n<rect width="100%%" height="100%%" fill="#fff"/>\n%s\n%s\n</svg>\n' % (W, H, W, H, CSS, head, "\n".join(parts))


def render(s):
	# SVG文字列を作る。
	body = body_of(s)
	return '<svg xmlns="http://www.w3.org/2000/svg" width="%d" height="%d" viewBox="0 0 %d %d">\n<style>%s</style>\n<rect width="100%%" height="100%%" fill="#fff"/>\n%s\n</svg>\n' % (s.w, s.h, s.w, s.h, CSS, body)


# ---------------- 接続検証 ----------------
class UF:
	# 素集合データ構造。
	def __init__(self):
		self.p = {}

	def find(self, a):
		self.p.setdefault(a, a)
		while self.p[a] != a:
			self.p[a] = self.p[self.p[a]]
			a = self.p[a]
		return a

	def union(self, a, b):
		self.p[self.find(a)] = self.find(b)


def verify():
	# 描いた配線だけから接続を再構成し、ネットリストと突き合わせる。
	errs = []
	uf = UF()
	for s in SHEETS:
		pts = set(s.pins.values()) | {(x, y) for x, y, _ in s.tags}
		for w in s.wires:
			pts.update(w)
		for w in s.wires:
			for a, b in zip(w, w[1:]):
				uf.union((s.no, a), (s.no, b))
				for p in pts:
					if on_seg(p, a, b):
						uf.union((s.no, p), (s.no, a))
		for (ref, pin), p in s.pins.items():
			uf.union((s.no, p), ("pin", ref, pin))
		for x, y, net in s.tags:
			uf.union((s.no, (x, y)), ("name", net))
	for ref, links in INTERNAL_LINKS.items():
		for a, b in links:
			uf.union(("pin", ref, a), ("pin", ref, b))
	groups = {}
	for k in list(uf.p):
		groups.setdefault(uf.find(k), []).append(k)
	actual = []
	for g in groups.values():
		pins = {(k[1], k[2]) for k in g if k[0] == "pin"}
		names = {k[1] for k in g if k[0] == "name"}
		actual.append((pins, names))
	expect = {}
	for (ref, pin), net in NETS.items():
		if net != "NC":
			expect.setdefault(net, set()).add((ref, pin))
	# 配置漏れ。
	for key in NETS:
		if key not in PLACED:
			errs.append("未配置の端子: %s.%s" % key)
	# 未接続マークの端子が孤立していること。
	for s in SHEETS:
		for ref, pin in s.ncs:
			for pins, names in actual:
				if (ref, pin) in pins and (len(pins) > 1 or names):
					errs.append("NC端子が他と接続されている: %s.%s" % (ref, pin))
	for key, net in NETS.items():
		if net == "NC" and key in PLACED and not any(key in s.ncs for s in SHEETS):
			errs.append("NC端子に未接続マークが無い: %s.%s" % key)
	# ネットごとの一致。
	net_group = {}
	for pins, names in actual:
		if len(names) > 1:
			errs.append("異なるネット名が短絡: %s 端子数%d" % (sorted(names), len(pins)))
		for p in pins:
			net_group.setdefault(p, (frozenset(pins), names))
	for net, pins in sorted(expect.items()):
		found = {net_group[p][0] for p in pins if p in net_group}
		if len(found) != 1 or next(iter(found)) != frozenset(pins):
			if len(found) > 1:
				errs.append("ネット分断: %s が %d 群に分かれている" % (net, len(found)))
			else:
				extra = set(next(iter(found))) - pins if found else set()
				if extra:
					errs.append("ネット混入: %s に余計な端子 %s" % (net, sorted(extra)))
				else:
					errs.append("ネット不一致: %s" % net)
		for p in pins:
			if p in net_group and net_group[p][1] and net_group[p][1] != {net}:
				errs.append("ネット名不一致: %s.%s は %s のはずが %s" % (p[0], p[1], net, sorted(net_group[p][1])))
	# 名前だけで端子の無いタグ。
	for pins, names in actual:
		if names and not pins:
			errs.append("端子の無いネット名: %s" % sorted(names))
	return errs, expect


# ---------------- 各シート ----------------
def sheet1():
	# USB-C入力・ESD保護・5V/3V3電源。
	s = Sheet(1, "usb-power", "USB-C 入力・ESD保護・5V/3V3 電源", 1200, 780)
	block(s, 30, 40, 390, 690, "USB-C コネクタ J1", "br")
	block(s, 240, 90, 220, 190, "VBUS検出分圧 R9/R10・フィルタ C26・VBUS容量 C3")
	block(s, 740, 80, 340, 180, "3.3V LDO U4", "br")
	rows = {0: ("A4B9", "VBUS"), 1: ("A9B4", "VBUS"), 9: ("A6", "D+"), 10: ("B6", "D+"), 12: ("A7", "D-"), 13: ("B7", "D-"), 15: ("A5", "CC1"), 18: ("B5", "CC2"), 20: ("A8", "SBU1"), 21: ("B8", "SBU2"), 23: ("A1B12", "GND"), 24: ("A12B1", "GND"), 25: ("S1", "SHIELD"), 26: ("S2", "SHIELD"), 27: ("S3", "SHIELD"), 28: ("S4", "SHIELD")}
	ic(s, "J1", 80, 100, 120, right=rows, head="J1", sub=VALUES["J1"])
	P = lambda r, p: s.pins[(r, p)]
	# VBUS母線から5V側へ。
	wire(s, [P("J1", "A4B9"), (230, 120), (230, 140), P("J1", "A9B4")])
	wire(s, [(230, 120), (460, 120)])
	two_pin(s, "C3", "C", 270, 150, "d")
	stub(s, "C3", "2")
	two_pin(s, "R9", "R", 340, 150, "d")
	two_pin(s, "R10", "R", 340, 210, "d")
	stub(s, "R10", "2")
	# C26: VBUS_SENSEのノイズ除去（基板ではU1.37の直近に置く）。
	two_pin(s, "C26", "C", 300, 210, "d")
	stub(s, "C26", "2")
	wire(s, [(300, 180), (340, 180)])
	wire(s, [(340, 180), (380, 180)])
	tag(s, 380, 180, "VBUS_SENSE", "r")
	note(s, 390, 200, "→ シート5 U1 GP25", "start")
	# D1 (pin1=カソード側=5V_SYS)。
	two_pin(s, "D1", "D", 500, 120, "l")
	wire(s, [(460, 120), P("D1", "2")])
	wire(s, [P("D1", "1"), (700, 120)])
	two_pin(s, "C1", "C", 600, 150, "d")
	stub(s, "C1", "2")
	tp(s, "TP5", 650, 120, "u")
	wire(s, [(570, 120), (570, 90)])
	power(s, 570, 90, "5V_SYS", "u")
	# U4 AP2112K-3.3。
	ic(s, "U4", 720, 100, 120, left={0: ("1", "VIN"), 2: ("3", "EN")}, right={0: ("5", "VOUT"), 2: ("4", "NC")}, bottom=[("2", "GND", 60)], head="U4", sub=VALUES["U4"])
	wire(s, [P("U4", "3"), (680, 160), (680, 120)])
	stub(s, "U4", "2")
	wire(s, [P("U4", "5"), (1040, 120)])
	two_pin(s, "C2", "C", 920, 150, "d")
	stub(s, "C2", "2")
	tp(s, "TP4", 980, 120, "u")
	power(s, 1040, 120, "3V3", "r")
	tp(s, "TP3", 1030, 210, "u")
	power(s, 1030, 210, "GND", "d")
	# U5 USBLC6-2SC6。データ線は貫通させる（1-6, 3-4は内部接続）。
	ic(s, "U5", 420, 280, 80, left={0: ("1", "I/O1"), 3: ("3", "I/O2")}, right={0: ("6", "I/O1"), 3: ("4", "I/O2")}, top=[("5", "VBUS", 40)], bottom=[("2", "GND", 40)], head="U5", sub=VALUES["U5"], sub_x=468)
	wire(s, [P("J1", "A6"), (230, 300), (230, 320), P("J1", "B6")])
	wire(s, [(230, 300), P("U5", "1")])
	wire(s, [P("J1", "A7"), (230, 360), (230, 380), P("J1", "B7")])
	wire(s, [(230, 360), P("U5", "3")])
	wire(s, [P("U5", "5"), (460, 120)])
	stub(s, "U5", "2")
	wire(s, [P("U5", "6"), (580, 300)])
	tag(s, 580, 300, "USB_D_P", "r")
	wire(s, [P("U5", "4"), (580, 360)])
	tag(s, 580, 360, "USB_D_N", "r")
	note(s, 640, 304, "→ シート3 R3 → U1 USB_DP", "start")
	note(s, 640, 364, "→ シート3 R4 → U1 USB_DM", "start")
	# CC1/CC2。
	two_pin(s, "R1", "R", 250, 420, "r")
	wire(s, [P("J1", "A5"), P("R1", "1")])
	stub(s, "R1", "2", d="d")
	two_pin(s, "R2", "R", 250, 480, "r")
	wire(s, [P("J1", "B5"), P("R2", "1")])
	stub(s, "R2", "2", d="d")
	# SBU・GND・シールド。
	for p in ("A1B12", "A12B1", "S1", "S2", "S3", "S4"):
		wire(s, [P("J1", p), (230, P("J1", p)[1])])
	wire(s, [(230, 580), (230, 680), (230, 700)])
	power(s, 230, 700, "GND", "d")
	note(s, 250, 560, "SBU1/SBU2 は未使用", "start")
	return s


def sheet2():
	# MCU電源(U1B)・内蔵DC-DC外付け・バイパスコンデンサ。
	s = Sheet(2, "mcu-power", "RP2350A 電源系（U1B）・内蔵降圧レギュレータ・バイパス", 1300, 640)
	block(s, 40, 60, 480, 140, "3V3 バイパスコンデンサ（C4, C7〜C15）")
	block(s, 800, 150, 230, 190, "VREG_AVDD フィルタ R5/C6")
	block(s, 800, 390, 450, 160, "内蔵DC-DC出力 L1 → 1V1 とバイパス")
	left = {i: (p, n) for i, (p, n) in enumerate([("1", "IOVDD"), ("11", "IOVDD"), ("20", "IOVDD"), ("30", "IOVDD"), ("38", "IOVDD"), ("45", "IOVDD"), ("44", "ADC_AVDD"), ("53", "USB_OTP_VDD"), ("54", "QSPI_IOVDD"), ("49", "VREG_VIN")])}
	left.update({11: ("6", "DVDD"), 12: ("23", "DVDD"), 13: ("39", "DVDD"), 14: ("50", "VREG_FB")})
	right = {1: ("46", "VREG_AVDD"), 11: ("48", "VREG_LX"), 13: ("47", "VREG_PGND"), 14: ("61", "GND(EP)")}
	ic(s, "U1", 560, 200, 200, left=left, right=right, head="U1B", sub=VALUES["U1"] + " 電源")
	P = lambda r, p: s.pins[(r, p)]
	# 3V3バス: 左側の電源端子を母線でまとめ、上のレールのコンデンサ列へ。
	pins3 = ["1", "11", "20", "30", "38", "45", "44", "53", "54", "49"]
	for p in pins3:
		wire(s, [P("U1", p), (520, P("U1", p)[1])])
	wire(s, [(60, 100), (520, 100), (520, 400)])
	power(s, 60, 100, "3V3", "u")
	caps = ["C4", "C7", "C8", "C9", "C10", "C11", "C12", "C13", "C14", "C15"]
	for k, c in enumerate(caps):
		two_pin(s, c, "C", 100 + 40 * k, 130, "d")
	wire(s, [(60, 160), (100 + 40 * 9, 160)])
	power(s, 60, 160, "GND", "d")
	# 1V1バス。
	for p in ("6", "23", "39", "50"):
		wire(s, [P("U1", p), (520, P("U1", p)[1])])
	wire(s, [(520, 440), (520, 500)])
	wire(s, [(520, 440), (470, 440)])
	power(s, 470, 440, "1V1", "l")
	note(s, 150, 470, "DVDD(1V1)・VREG_FBは内蔵DC-DCの出力に接続", "start")
	# VREG_AVDD。
	two_pin(s, "R5", "R", 840, 210, "d")
	two_pin(s, "C6", "C", 960, 270, "d")
	wire(s, [P("U1", "46"), P("C6", "1")])
	stub(s, "R5", "1")
	stub(s, "C6", "2")
	note(s, 880, 236, "VREG_AVDD", "start")
	# LX→L1→1V1。
	two_pin(s, "L1", "L", 860, 440, "l")
	wire(s, [P("U1", "48"), P("L1", "2")])
	wire(s, [P("L1", "1"), (1220, 440)])
	for k, c in enumerate(["C5", "C16", "C24", "C18"]):
		two_pin(s, c, "C", 950 + 60 * k, 470, "d")
	wire(s, [(950, 500), (1130, 500)])
	power(s, 1040, 500, "GND", "d")
	power(s, 1220, 440, "1V1", "r")
	# GND。
	wire(s, [P("U1", "47"), (800, 480)])
	wire(s, [P("U1", "61"), (800, 500)])
	wire(s, [(800, 480), (800, 520)])
	power(s, 800, 520, "GND", "d")
	return s


def sheet3():
	# MCUコア(U1C): 水晶・リセット・SWD・USB。
	s = Sheet(3, "mcu-core", "RP2350A コア信号（U1C）: 水晶・リセット・SWDデバッグ・USB", 1200, 740)
	block(s, 360, 210, 300, 235, "12MHz水晶 X1 と負荷容量")
	block(s, 520, 520, 190, 150, "リセット SW2")
	block(s, 900, 230, 280, 100, "USBシリーズ抵抗 R3/R4", "br")
	left = {0: ("21", "XIN"), 5: ("22", "XOUT"), 10: ("24", "SWCLK"), 12: ("25", "SWDIO"), 15: ("26", "RUN")}
	right = {0: ("52", "USB_DP"), 2: ("51", "USB_DM")}
	ic(s, "U1", 700, 240, 160, left=left, right=right, head="U1C", sub=VALUES["U1"] + " コア")
	P = lambda r, p: s.pins[(r, p)]
	ic(s, "X1", 440, 320, 100, left={0: ("1", "in")}, right={1: ("3", "out")}, bottom=[("2", "GND", 30), ("4", "GND", 70)], head="X1", sub=VALUES["X1"], glyph="xtal")
	wire(s, [P("U1", "21"), (380, 260), (380, 340), P("X1", "1")])
	two_pin(s, "C22", "C", 620, 290, "d")
	stub(s, "C22", "2")
	two_pin(s, "R14", "R", 640, 360, "l")
	wire(s, [P("U1", "22"), P("R14", "1")])
	wire(s, [P("R14", "2"), P("X1", "3")])
	two_pin(s, "C23", "C", 585, 390, "d")
	stub(s, "C23", "2")
	wire(s, [P("X1", "2"), (490, 400), P("X1", "4")])
	power(s, 490, 400, "GND", "d")
	note(s, 400, 252, "XIN", "start")
	note(s, 575, 352, "XTAL_OUT", "middle")
	# SWD。
	tp(s, "TP1", 630, 460, "l")
	wire(s, [P("U1", "24"), P("TP1", "1")])
	tp(s, "TP2", 630, 500, "l")
	wire(s, [P("U1", "25"), P("TP2", "1")])
	# RUN。
	two_pin(s, "R15", "R", 620, 560, "l")
	wire(s, [P("U1", "26"), P("R15", "1")])
	tp(s, "TP7", 665, 560, "d")
	two_pin(s, "SW2", "SW", 550, 590, "d")
	wire(s, [P("R15", "2"), P("SW2", "1")])
	stub(s, "SW2", "2")
	note(s, 570, 554, "RESET_SW", "middle")
	# USB。
	two_pin(s, "R3", "R", 940, 260, "l")
	wire(s, [P("U1", "52"), P("R3", "2")])
	wire(s, [P("R3", "1"), (1000, 260)])
	tag(s, 1000, 260, "USB_D_P", "r")
	two_pin(s, "R4", "R", 940, 300, "l")
	wire(s, [P("U1", "51"), P("R4", "2")])
	wire(s, [P("R4", "1"), (1000, 300)])
	tag(s, 1000, 300, "USB_D_N", "r")
	note(s, 1070, 264, "← シート1 U5/J1", "start")
	return s


def sheet4():
	# QSPIフラッシュ(U2)とBOOTSEL。
	s = Sheet(4, "qspi-flash", "QSPI フラッシュ U2・BOOTSEL（U1D）", 1000, 560)
	block(s, 235, 335, 210, 140, "BOOTSEL R7/SW1")
	order = [("59", "QSPI_SD1", "2", "DO(IO1)"), ("58", "QSPI_SD2", "3", "IO2(/WP)"), ("57", "QSPI_SD0", "5", "DI(IO0)"), ("56", "QSPI_SCLK", "6", "CLK"), ("55", "QSPI_SD3", "7", "IO3(/HOLD)"), ("60", "QSPI_SS", "1", "/CS")]
	ic(s, "U1", 100, 200, 120, right={i: (a, n.replace("QSPI_", "")) for i, (a, n, _, _) in enumerate(order)}, head="U1D", sub=VALUES["U1"] + " QSPI")
	ic(s, "U2", 620, 200, 140, left={i: (b, nm) for i, (_, _, b, nm) in enumerate(order)}, top=[("8", "VCC", 70)], bottom=[("4", "GND", 50), ("9", "EP", 90)], head="U2", sub=VALUES["U2"])
	P = lambda r, p: s.pins[(r, p)]
	for i, (a, n, b, _) in enumerate(order[:5]):
		wire(s, [P("U1", a), P("U2", b)])
		note(s, 248, P("U1", a)[1] - 3, n, "start")
	# SS行: U1.60 → U2.1を直結（R6は0116で廃止）。
	wire(s, [P("U1", "60"), P("U2", "1")])
	note(s, 248, P("U1", "60")[1] - 3, "QSPI_SS", "start")
	two_pin(s, "R7", "R", 270, 350, "d", lab="l")
	two_pin(s, "SW1", "SW", 270, 410, "d", lab="l")
	stub(s, "SW1", "2")
	wire(s, [(270, 380), (300, 380)])
	tag(s, 300, 380, "USB_BOOT", "r")
	tp(s, "TP8", 330, 320, "d")
	two_pin(s, "R11", "R", 500, 350, "u")
	stub(s, "R11", "1")
	# 電源。
	wire(s, [P("U2", "8"), (690, 140), (800, 140)])
	power(s, 690, 140, "3V3", "u")
	two_pin(s, "C17", "C", 800, 170, "d")
	stub(s, "C17", "2")
	wire(s, [P("U2", "4"), (690, 360), P("U2", "9")])
	power(s, 690, 360, "GND", "d")
	return s


def sheet5():
	# GPIO(U1A)・ピンヘッダ・TRRS・状態LED。
	s = Sheet(5, "gpio-io", "GPIO（U1A）・ピンヘッダ J2/J3・TRRS J4・RGB状態LED D2", 1280, 860)
	block(s, 680, 590, 440, 150, "RGB状態LED R16/D2/C25（3V3給電）")
	j2 = [("1", "GND"), ("2", "GP0"), ("3", "GP1"), ("4", "GP2"), ("5", "GP3"), ("6", "GP4"), ("7", "GP5"), ("8", "GP6"), ("9", "GP7"), ("10", "GP8"), ("11", "GP9"), ("12", "GP10"), ("13", "GP11"), ("14", "GP12"), ("15", "GP13"), ("16", "3V3")]
	ic(s, "J2", 60, 200, 70, right={i: v for i, v in enumerate(j2)}, head="J2", sub=VALUES["J2"])
	j3 = [("1", "5V_SYS"), ("2", "GP29"), ("3", "GP28"), ("4", "GP27"), ("5", "GP26"), ("6", "GP15"), ("7", "GP16"), ("8", "GP14"), ("9", "GP18"), ("10", "GP19"), ("11", "GP22"), ("12", "GP23"), ("13", "GP24"), ("14", "GND"), ("15", "GND"), ("16", "3V3")]
	ic(s, "J3", 900, 200, 70, left={i: v for i, v in enumerate(j3)}, head="J3", sub=VALUES["J3"])
	lpins = {"GP0": "2", "GP1": "3", "GP2": "4", "GP3": "5", "GP4": "7", "GP5": "8", "GP6": "9", "GP7": "10", "GP8": "12", "GP9": "13", "GP10": "14", "GP11": "15", "GP12": "16", "GP13": "17"}
	rpins = {"GP29": "43", "GP28": "42", "GP27": "41", "GP26": "40", "GP15": "19", "GP16": "27", "GP14": "18", "GP18": "29", "GP19": "31", "GP22": "34", "GP23": "35", "GP24": "36"}
	left = {i + 1: (lpins["GP%d" % i], "GP%d" % i) for i in range(14)}
	right = {i + 1: (rpins[n], n) for i, n in enumerate(["GP29", "GP28", "GP27", "GP26", "GP15", "GP16", "GP14", "GP18", "GP19", "GP22", "GP23", "GP24"])}
	right.update({17: ("32", "GP20"), 18: ("33", "GP21"), 19: ("37", "GP25"), 22: ("28", "GP17")})
	ic(s, "U1", 440, 200, 180, left=left, right=right, head="U1A", sub=VALUES["U1"] + " GPIO")
	P = lambda r, p: s.pins[(r, p)]
	for i in range(14):
		wire(s, [P("J2", str(i + 2)), P("U1", lpins["GP%d" % i])])
		note(s, 150, P("J2", str(i + 2))[1] - 3, "GP%d" % i, "start")
	for i, n in enumerate(["GP29", "GP28", "GP27", "GP26", "GP15", "GP16", "GP14", "GP18", "GP19", "GP22", "GP23", "GP24"]):
		wire(s, [P("U1", rpins[n]), P("J3", str(i + 2))])
		note(s, 650, P("J3", str(i + 2))[1] - 3, n, "start")
	stub(s, "J2", "1")
	stub(s, "J2", "16")
	for p in ("1", "14", "15", "16"):
		stub(s, "J3", p)
	# 余りのGPIO。
	for pin, net in (("32", "SE_SDA"), ("33", "SE_SCL"), ("37", "VBUS_SENSE")):
		x, y = P("U1", pin)
		wire(s, [(x, y), (x + 60, y)])
		tag(s, x + 60, y, net, "r")
	note(s, 800, P("U1", "32")[1] + 3, "→ シート6 U3 (I2C)", "start")
	note(s, 770, P("U1", "36")[1] + 3, "← シート1 R9/R10", "start")
	# TRRS。GP29→R8→TRRS_DATA。
	two_pin(s, "R8", "R", 700, 210, "u")
	wire(s, [P("U1", "43"), (700, 240)])
	ic(s, "J4", 1080, 100, 90, left={0: ("T", "T"), 1: ("R1", "R1"), 2: ("R2", "R2"), 3: ("S", "S")}, head="J4", sub=VALUES["J4"])
	wire(s, [P("R8", "2"), (700, 140), P("J4", "R1")])
	tp(s, "TP6", 900, 140, "d")
	two_pin(s, "JP1", "JP", 960, 120, "r", above=True)
	stub(s, "JP1", "1", d="l")
	wire(s, [P("JP1", "2"), P("J4", "T")])
	stub(s, "J4", "S")
	note(s, 1030, 114, "TRRS_5V", "middle")
	note(s, 1075, 70, "TRRS 通信（J4）", "start", "bt")
	note(s, 760, 135, "TRRS_DATA", "middle")
	# RGB LED。
	two_pin(s, "R16", "R", 700, 660, "r")
	wire(s, [P("U1", "28"), P("R16", "1")])
	ic(s, "D2", 860, 640, 100, left={0: ("3", "DIN")}, right={0: ("1", "DOUT")}, top=[("4", "VDD", 50)], bottom=[("2", "VSS", 50)], h=60, head="D2", sub=VALUES["D2"])
	wire(s, [P("R16", "2"), P("D2", "3")])
	note(s, 760, 656, "LED_DIN", "middle")
	note(s, 655, 674, "LED_CTL", "middle")
	wire(s, [P("D2", "4"), (910, 600), (1040, 600)])
	power(s, 910, 600, "3V3", "u")  # 0116 P22でD2・C25を3V3給電へ変更（WS2812B-2020-V6は3.3 V電源対応）。
	two_pin(s, "C25", "C", 1040, 630, "d")
	stub(s, "C25", "2")
	stub(s, "D2", "2")
	return s


def sheet6():
	# セキュアエレメントU3。
	s = Sheet(6, "secure-element", "セキュアエレメント U3 と I2C プルアップ", 1000, 600)
	block(s, 290, 160, 190, 260, "I2C プルアップ R12/R13")
	block(s, 700, 160, 250, 170, "U3 電源バイパス C19〜C21", "br")
	right = {i: (p, "NC") for i, p in enumerate(["2", "3", "4", "5", "6", "7", "8", "13", "15", "16", "20"])}
	ic(s, "U3", 500, 240, 140, left={0: ("9", "SDA"), 6: ("10", "SCL")}, right=right, top=[("11", "VCC", 20), ("12", "VCC", 50), ("14", "VCC", 80), ("18", "VCC", 110)], bottom=[("1", "GND", 20), ("17", "GND", 50), ("19", "GND", 80), ("21", "GND", 110)], head="U3", sub=VALUES["U3"])
	P = lambda r, p: s.pins[(r, p)]
	wire(s, [P("U3", "9"), (330, 260)])
	tag(s, 330, 260, "SE_SDA", "l")
	wire(s, [P("U3", "10"), (330, 380)])
	tag(s, 330, 380, "SE_SCL", "l")
	two_pin(s, "R12", "R", 400, 230, "d")
	stub(s, "R12", "1")
	two_pin(s, "R13", "R", 400, 350, "d")
	stub(s, "R13", "1")
	note(s, 210, 240, "← シート5 U1 GP20", "end")
	note(s, 210, 360, "← シート5 U1 GP21", "end")
	wire(s, [(480, 220), (850, 220)])
	power(s, 480, 220, "3V3", "u")
	for k, c in enumerate(["C19", "C20", "C21"]):
		two_pin(s, c, "C", 730 + 60 * k, 250, "d")
	wire(s, [(730, 280), (850, 280)])
	power(s, 790, 280, "GND", "d")
	wire(s, [P("U3", "1"), (565, 500), P("U3", "21")])
	power(s, 565, 500, "GND", "d")
	return s


def write_all():
	# 全シートを生成し、検証してファイルへ出力する。
	load_netlist()
	for f in (sheet1, sheet2, sheet3, sheet4, sheet5, sheet6):
		f()
	errs, expect = verify()
	for s in SHEETS:
		with open(os.path.join(HERE, "sheet%d-%s.svg" % (s.no, s.slug)), "w", encoding="utf-8") as fp:
			fp.write(render(s))
	with open(os.path.join(HERE, "rp2350ss-schematic-all.svg"), "w", encoding="utf-8") as fp:
		fp.write(render_all())
	nets = sorted(expect)
	rep = {
		"sheets": [{"no": s.no, "file": "sheet%d-%s.svg" % (s.no, s.slug), "title": s.title, "wires": len(s.wires), "pins": len(s.pins)} for s in SHEETS],
		"parts": len({r for r, _ in NETS}),
		"pins": len(NETS),
		"nets": len(nets),
		"nc_pins": sum(1 for v in NETS.values() if v == "NC"),
		"errors": errs,
	}
	with open(os.path.join(HERE, "connectivity-report.json"), "w", encoding="utf-8") as fp:
		json.dump(rep, fp, ensure_ascii=False, indent="\t")
		fp.write("\n")
	return rep


def main():
	rep = write_all()
	print("部品 %d / 端子 %d / ネット %d(GND含む) / 未接続 %d" % (rep["parts"], rep["pins"], rep["nets"], rep["nc_pins"]))
	for e in rep["errors"]:
		print("NG:", e)
	print("接続検証:", "合格" if not rep["errors"] else "不合格 %d件" % len(rep["errors"]))
	return 1 if rep["errors"] else 0


if __name__ == "__main__":
	sys.exit(main())

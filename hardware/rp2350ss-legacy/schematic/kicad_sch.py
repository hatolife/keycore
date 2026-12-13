#! /usr/bin/env python3
# -*- coding: utf-8 -*-
# RP2350ss のKiCad回路図（.kicad_sch、KiCad 7形式）を生成し、KiCadのネットリスト出力で接続を検証する。
# generate.pyが描くSVG回路図の端子座標・配線・ネットタグ・未接続マークをそのまま流用する。
# 部品記号は端子位置から作る簡易な箱で、端子の電気的種別はすべてpassiveとする（ERC用の種別は未設定）。
import os
import re
import shutil
import subprocess
import sys
import tempfile
import uuid

import generate as g

OUT = os.path.join(g.HERE, "kicad")
PROJECT = "rp2350ss"
S = 0.254              # SVGの1単位をmmへ換算する係数（5単位＝1.27 mmの格子）。
OX, OY = 20.32, 20.32  # 図面上の原点のずれ（mm）。
PL = 1.27              # 端子の長さ（mm）。
NS = uuid.UUID("6d1f5a52-3c1e-4c55-9a3b-2350a5500000")
ROOT_UUID = str(uuid.uuid5(NS, "root"))
LABELED = {}  # (シート, ネット) -> 名前を付けた端子。同じシートで同名の群が複数あれば配線漏れの疑い。


def uid(*k):
	# 再生成しても変わらないUUIDを作る。
	return str(uuid.uuid5(NS, "/".join(str(x) for x in k)))


def mm(v):
	# 数値をKiCadの座標表記にする。
	return ("%.4f" % v).rstrip("0").rstrip(".")


def q(t):
	# 文字列を引用符で囲む。
	return '"%s"' % t.replace("\\", "\\\\").replace('"', '\\"')


def pt(p):
	# SVG座標をmm座標へ変換する。
	return (OX + p[0] * S, OY + p[1] * S)


def build_sheets():
	# generate.pyのシートを組み立てる。
	g.load_netlist()
	for f in (g.sheet1, g.sheet2, g.sheet3, g.sheet4, g.sheet5, g.sheet6):
		f()
	return g.SHEETS


def units_of():
	# 部品ごとに、端子を置いたシートをユニット番号へ割り当てる（U1はシート2〜5の4ユニット）。
	u = {}
	for s in g.SHEETS:
		for ref, _ in s.pins:
			u.setdefault(ref, [])
			if s.no not in u[ref]:
				u[ref].append(s.no)
	return u


def body_box(pins):
	# 端子の内側端から本体の箱（mm、記号原点基準のSVG向き）を求める。
	inner = [(x - dx * PL, y - dy * PL) for (x, y), (dx, dy) in pins]
	x0, x1 = min(p[0] for p in inner), max(p[0] for p in inner)
	y0, y1 = min(p[1] for p in inner), max(p[1] for p in inner)
	ds = {d for _, d in pins}
	if x1 - x0 < 1.5:
		if ds <= {(1, 0)}:
			x0 -= 3.81
		elif ds <= {(-1, 0)}:
			x1 += 3.81
		else:
			x0, x1 = x0 - 0.762, x1 + 0.762
	if y1 - y0 < 1.5:
		if ds <= {(0, 1)}:
			y0 -= 3.81
		elif ds <= {(0, -1)}:
			y1 += 3.81
		else:
			y0, y1 = y0 - 0.762, y1 + 0.762
	return x0, y0, x1, y1


def ang(d):
	# 外向きの方向から、端子の向き（接続点から本体へ、記号ライブラリのy上向き座標）を求める。
	dx, dy = d
	return {(-1, 0): 0, (0, 1): 90, (1, 0): 180, (0, -1): 270}[(dx, dy)]


def collect_parts(units):
	# 部品ごと・ユニットごとの端子（記号原点からの相対mm）と記号原点を集める。
	parts = {}
	for s in g.SHEETS:
		for (ref, pin), p in s.pins.items():
			x, y = pt(p)
			parts.setdefault(ref, {}).setdefault(units[ref].index(s.no) + 1, {"sheet": s.no, "pins": []})["pins"].append((pin, (x, y), s.pdir[(ref, pin)]))
	for ref, us in parts.items():
		for un, u in us.items():
			xs = [p[1][0] for p in u["pins"]]
			ys = [p[1][1] for p in u["pins"]]
			u["origin"] = (round((min(xs) + max(xs)) / 2 / 1.27) * 1.27, round((min(ys) + max(ys)) / 2 / 1.27) * 1.27)
			ox, oy = u["origin"]
			u["rel"] = [(pin, (x - ox, y - oy), d) for pin, (x, y), d in u["pins"]]
			u["box"] = body_box([(r, d) for _, r, d in u["rel"]])
	return parts


def lib_symbol(ref, us):
	# 部品1つ分の記号定義（lib_symbols内）を作る。
	name = "%s:%s" % (PROJECT, ref)
	val = g.VALUES.get(ref, ref)
	out = ['\t\t(symbol %s (in_bom yes) (on_board yes)' % q(name)]
	out.append('\t\t\t(property "Reference" %s (at 0 0 0) (effects (font (size 1.27 1.27))))' % q(re.sub(r"\d+$", "", ref)))
	out.append('\t\t\t(property "Value" %s (at 0 0 0) (effects (font (size 1.27 1.27))))' % q(val))
	out.append('\t\t\t(property "Footprint" "" (at 0 0 0) (effects (font (size 1.27 1.27)) hide))')
	out.append('\t\t\t(property "Datasheet" "" (at 0 0 0) (effects (font (size 1.27 1.27)) hide))')
	for un in sorted(us):
		u = us[un]
		x0, y0, x1, y1 = u["box"]
		out.append('\t\t\t(symbol %s' % q("%s_%d_1" % (ref, un)))
		out.append('\t\t\t\t(rectangle (start %s %s) (end %s %s) (stroke (width 0.254) (type default)) (fill (type background)))' % (mm(x0), mm(-y0), mm(x1), mm(-y1)))
		for pin, (x, y), d in sorted(u["rel"], key=lambda t: t[0]):
			out.append('\t\t\t\t(pin passive line (at %s %s %d) (length %s) (name "~" (effects (font (size 1.016 1.016)))) (number %s (effects (font (size 1.016 1.016)))))' % (mm(x), mm(-y), ang(d), mm(PL), q(pin)))
		out.append('\t\t\t)')
	out.append('\t\t)')
	return out


def split_wires(s):
	# 配線を、他の配線端・端子・タグが乗る点で分割し、接続をすべて端点同士にする。
	pts = set(s.pins.values()) | {(x, y) for x, y, _ in s.tags}
	for w in s.wires:
		pts.update(w)
	segs = set()
	for w in s.wires:
		for a, b in zip(w, w[1:]):
			on = sorted({p for p in pts if g.on_seg(p, a, b)} | {a, b})
			for c, d in zip(on, on[1:]):
				if c != d:
					segs.add((c, d))
	return sorted(segs)


def sheet_file(s, parts, sheet_uuid):
	# シート1枚分の.kicad_schを作る。
	syms = sorted({ref for ref, us in parts.items() for u in us.values() if u["sheet"] == s.no})
	out = ['(kicad_sch (version 20230121) (generator eeschema)', '\t(uuid %s)' % q(uid("sheet", s.no)), '\t(paper "A3")']
	out.append('\t(title_block (title %s) (comment 1 "製造不可・暫定。generate.py / kicad_sch.pyで生成。") (comment 2 "接続はpin-netlist-rgb-draft.txtと照合する。"))' % q(s.title))
	out.append('\t(lib_symbols')
	for ref in syms:
		out += lib_symbol(ref, parts[ref])
	out.append('\t)')
	for x, y in sorted(g.junctions(s)):
		X, Y = pt((x, y))
		out.append('\t(junction (at %s %s) (diameter 0) (color 0 0 0 0) (uuid %s))' % (mm(X), mm(Y), q(uid("j", s.no, x, y))))
	for ref, pin in s.ncs:
		X, Y = pt(s.pins[(ref, pin)])
		out.append('\t(no_connect (at %s %s) (uuid %s))' % (mm(X), mm(Y), q(uid("nc", ref, pin))))
	for a, b in split_wires(s):
		A, B = pt(a), pt(b)
		out.append('\t(wire (pts (xy %s %s) (xy %s %s)) (stroke (width 0) (type default)) (uuid %s))' % (mm(A[0]), mm(A[1]), mm(B[0]), mm(B[1]), q(uid("w", s.no, a, b))))
	for x, y, net in s.tags:
		X, Y = pt((x, y))
		out.append('\t(global_label %s (shape passive) (at %s %s 0) (fields_autoplaced) (effects (font (size 1.27 1.27)) (justify left)) (uuid %s))' % (q(net), mm(X), mm(Y), q(uid("gl", s.no, x, y, net))))
	uf = g.UF()
	for a, b in split_wires(s):
		uf.union(a, b)
	named = {uf.find((x, y)) for x, y, _ in s.tags}
	for (ref, pin), p in sorted(s.pins.items()):
		net = g.NETS[(ref, pin)]
		if net == "NC" or uf.find(p) in named:
			continue
		named.add(uf.find(p))
		LABELED.setdefault((s.no, net), []).append((ref, pin))
		X, Y = pt(p)
		out.append('\t(label %s (at %s %s 0) (fields_autoplaced) (effects (font (size 1.016 1.016)) (justify left bottom)) (uuid %s))' % (q(net), mm(X), mm(Y), q(uid("lb", s.no, ref, pin))))	# 名前の無い接続群は端子の接続点に名前を付ける（U5の内部結線も名前でつなぐ）。
	tx, ty = pt((20, 30))
	out.append('\t(text %s (at %s %s 0) (effects (font (size 2.54 2.54)) (justify left)) (uuid %s))' % (q("シート %d: %s" % (s.no, s.title)), mm(tx), mm(ty), q(uid("title", s.no))))
	for ref in syms:
		for un, u in parts[ref].items():
			if u["sheet"] != s.no:
				continue
			ox, oy = u["origin"]
			x0, y0, x1, y1 = u["box"]
			dnp = " (dnp yes)" if ref in g.DNP else ""
			out.append('\t(symbol (lib_id %s) (at %s %s 0) (unit %d) (in_bom yes) (on_board yes)%s (uuid %s)' % (q("%s:%s" % (PROJECT, ref)), mm(ox), mm(oy), un, dnp, q(uid("sym", ref, un))))
			out.append('\t\t(property "Reference" %s (at %s %s 0) (effects (font (size 1.27 1.27)) (justify left)))' % (q(ref), mm(ox + x1 + 0.508), mm(oy + y0 + 1.27)))
			out.append('\t\t(property "Value" %s (at %s %s 0) (effects (font (size 1.27 1.27)) (justify left)))' % (q(g.VALUES.get(ref, ref)), mm(ox + x1 + 0.508), mm(oy + y0 + 3.048)))
			out.append('\t\t(property "Footprint" "" (at %s %s 0) (effects (font (size 1.27 1.27)) hide))' % (mm(ox), mm(oy)))
			out.append('\t\t(property "Datasheet" "" (at %s %s 0) (effects (font (size 1.27 1.27)) hide))' % (mm(ox), mm(oy)))
			for pin, _, _ in sorted(u["rel"], key=lambda t: t[0]):
				out.append('\t\t(pin %s (uuid %s))' % (q(pin), q(uid("pin", ref, pin))))
			out.append('\t\t(instances (project %s (path %s (reference %s) (unit %d))))' % (q(PROJECT), q("/%s/%s" % (ROOT_UUID, sheet_uuid)), q(ref), un))
			out.append('\t)')
	out.append(')')
	return "\n".join(out) + "\n"


def root_file(sheets):
	# 6枚のシートを並べた最上位シートを作る。
	out = ['(kicad_sch (version 20230121) (generator eeschema)', '\t(uuid %s)' % q(ROOT_UUID), '\t(paper "A3")']
	out.append('\t(title_block (title "RP2350ss (SSS44) 回路図案") (comment 1 "製造不可・暫定。generate.py / kicad_sch.pyで生成。"))')
	out.append('\t(lib_symbols)')
	for i, s in enumerate(sheets):
		x, y = 25.4 + (i % 3) * 127, 38.1 + (i // 3) * 76.2
		su = uid("sheetsym", s.no)
		fn = "sheet%d-%s.kicad_sch" % (s.no, s.slug)
		out.append('\t(sheet (at %s %s) (size 101.6 50.8) (fields_autoplaced) (stroke (width 0.1524) (type solid)) (fill (color 0 0 0 0.0000)) (uuid %s)' % (mm(x), mm(y), q(su)))
		out.append('\t\t(property "Sheetname" %s (at %s %s 0) (effects (font (size 1.27 1.27)) (justify left bottom)))' % (q("%d %s" % (s.no, s.slug)), mm(x), mm(y - 0.7)))
		out.append('\t\t(property "Sheetfile" %s (at %s %s 0) (effects (font (size 1.27 1.27)) (justify left top)))' % (q(fn), mm(x), mm(y + 51.4)))
		out.append('\t\t(instances (project %s (path %s (page %s))))' % (q(PROJECT), q("/" + ROOT_UUID), q(str(i + 2))))
		out.append('\t)')
	out.append('\t(sheet_instances (path "/" (page "1")))')
	out.append(')')
	return "\n".join(out) + "\n"


def write_files():
	# 全ファイルを書き出す。
	sheets = build_sheets()
	units = units_of()
	parts = collect_parts(units)
	if os.path.isdir(OUT):
		shutil.rmtree(OUT)
	os.makedirs(OUT)
	for s in sheets:
		with open(os.path.join(OUT, "sheet%d-%s.kicad_sch" % (s.no, s.slug)), "w", encoding="utf-8") as fp:
			fp.write(sheet_file(s, parts, uid("sheetsym", s.no)))
	with open(os.path.join(OUT, PROJECT + ".kicad_sch"), "w", encoding="utf-8") as fp:
		fp.write(root_file(sheets))
	with open(os.path.join(OUT, PROJECT + ".kicad_pro"), "w", encoding="utf-8") as fp:
		fp.write('{\n\t"meta": {\n\t\t"filename": "%s.kicad_pro",\n\t\t"version": 1\n\t}\n}\n' % PROJECT)
	return parts


def parse_netlist(path):
	# kicad-cliが出力したS式ネットリストから、ネット名と端子の組を読む。
	txt = open(path, encoding="utf-8").read()
	nets = {}
	for m in re.finditer(r'\(net \(code "?\d+"?\) \(name "((?:[^"\\]|\\.)*)"\)(.*?)\)\s*(?=\(net |\)\s*\)\s*$)', txt, re.S):
		nodes = set(re.findall(r'\(node \(ref "([^"]+)"\) \(pin "([^"]+)"\)', m.group(2)))
		nets[m.group(1).rsplit("/", 1)[-1]] = nodes	# 局所ラベルはシート名が前に付くので除く。
	return nets


def verify_kicad():
	# kicad-cliでネットリストを出力し、pin-netlist-rgb-draft.txtと突き合わせる。
	if not shutil.which("kicad-cli"):
		return None, ["kicad-cli が無いため未検証"]
	tmp = tempfile.mkdtemp()
	try:
		out = os.path.join(tmp, "net.net")
		r = subprocess.run(["kicad-cli", "sch", "export", "netlist", "--format", "kicadsexpr", "-o", out, os.path.join(OUT, PROJECT + ".kicad_sch")], capture_output=True, text=True)
		if r.returncode or not os.path.exists(out):
			return None, ["kicad-cli のネットリスト出力に失敗: " + (r.stderr or r.stdout)[-300:]]
		nets = parse_netlist(out)
	finally:
		shutil.rmtree(tmp)
	expect = {}
	for key, net in g.NETS.items():
		expect.setdefault(net, set()).add(key)
	errs = []
	for net, pins in sorted(expect.items()):
		if net == "NC":
			for p in pins:
				own = [n for n, v in nets.items() if p in v]
				if len(own) != 1 or len(nets[own[0]]) != 1:
					errs.append("NC端子が孤立していない: %s.%s" % p)
			continue
		got = nets.get(net)
		if got is None:
			errs.append("ネットが無い: %s" % net)
		elif got != pins:
			errs.append("ネット不一致: %s 不足%s 余分%s" % (net, sorted(pins - got), sorted(got - pins)))
	internal = {(ref, x) for ref, ls in g.INTERNAL_LINKS.items() for l in ls for x in l}
	for (no, net), pins in sorted(LABELED.items()):
		if len(pins) > 1 and len([p for p in pins if p not in internal]) > 1:
			errs.append("シート%dで%sが名前だけで%d群に分かれている（配線漏れの疑い）: %s" % (no, net, len(pins), pins))
	known = set(expect) - {"NC"}
	for n, v in nets.items():
		if n not in known and len(v) > 1:
			errs.append("名前の無い複数端子ネット: %s %s" % (n, sorted(v)))
	return len([n for n in nets if n in known]), errs


def main():
	parts = write_files()
	nn, errs = verify_kicad()
	print("KiCad回路図: %s（部品 %d、記号ユニット %d）" % (os.path.relpath(OUT, g.PARENT), len(parts), sum(len(u) for u in parts.values())))
	for e in errs:
		print("NG:", e)
	if nn is None:
		print("KiCadネットリスト照合: 未実施")
		return 1
	print("KiCadネットリスト照合: ネット %d、%s" % (nn, "合格" if not errs else "不合格 %d件" % len(errs)))
	return 1 if errs else 0


if __name__ == "__main__":
	sys.exit(main())

#!/usr/bin/env python3
"""Collect KiCad DRC and filled-copper evidence without rewriting the input."""
import argparse
from collections import Counter
import hashlib
import json
from pathlib import Path
import shutil
import subprocess
import tempfile

import pcbnew


def digest(path):
	return hashlib.sha256(path.read_bytes()).hexdigest()


def inspect(source, cut_y):
	cut = pcbnew.FromMM(cut_y)
	source_sha256 = digest(source)
	with tempfile.TemporaryDirectory(prefix='rp2350ss-drc-') as tmp:
		work = Path(tmp)
		board_copy = work / source.name
		shutil.copyfile(source, board_copy)
		rules = {}
		for suffix in ('.kicad_pro', '.kicad_dru'):
			original = source.with_suffix(suffix)
			if original.is_file():
				dest = work / original.name
				shutil.copyfile(original, dest)
				rules[suffix] = digest(dest)
		if digest(board_copy) != source_sha256:
			raise ValueError('board changed during snapshot')
		drc_path = work / 'report.json'
		subprocess.run([
			'kicad-cli', 'pcb', 'drc', '--format', 'json', '--severity-all',
			'--refill-zones', '--save-board', '--output', str(drc_path), str(board_copy),
		], check=True, stdout=subprocess.DEVNULL)
		report = json.loads(drc_path.read_text(encoding='utf-8'))
		board = pcbnew.LoadBoard(str(board_copy))
		crossings = Counter()
		for track in board.GetTracks():
			if isinstance(track, pcbnew.PCB_VIA):
				low = high = track.GetPosition().y
				width = max(track.GetWidth(track.TopLayer()), track.GetWidth(track.BottomLayer()))
				layers = f'{board.GetLayerName(track.TopLayer())}:{board.GetLayerName(track.BottomLayer())}'
			elif isinstance(track, pcbnew.PCB_ARC):
				raise ValueError('unsupported curved track in cut inspection')
			else:
				low, high = sorted((track.GetStart().y, track.GetEnd().y))
				width = track.GetWidth()
				layers = track.GetLayerName()
			if 2 * low - width <= 2 * cut <= 2 * high + width:
				crossings[f'{track.GetNetname()}/{layers}'] += 1
		ground = []
		for zone in board.Zones():
			if zone.GetIsRuleArea() or zone.GetNetname() != 'GND' or not zone.IsOnLayer(pcbnew.In1_Cu):
				continue
			polygons = zone.GetFilledPolysList(pcbnew.In1_Cu)
			for index in range(polygons.OutlineCount()):
				outline = polygons.COutline(index)
				ys = [outline.CPoint(i).y for i in range(outline.PointCount())]
				ground.append({
					'y_min_mm': pcbnew.ToMM(min(ys)), 'y_max_mm': pcbnew.ToMM(max(ys)),
					'cut_intersects_y_bounds': min(ys) <= cut <= max(ys),
				})
		if digest(source) != source_sha256:
			raise ValueError('board changed during inspection')
		def buckets(entries):
			return dict(Counter(f"{item['severity']}/{item['type']}" for item in entries))

		return {
			'board': source.name, 'source_sha256': source_sha256, 'rules': rules,
			'kicad_version': report['kicad_version'], 'cut_y_mm': cut_y,
			'drc_filled': buckets(report['violations']),
			'unconnected': buckets(report['unconnected_items']),
			'track_and_via_cut_intersections': dict(crossings),
			'ground_in1_outline_bounds': sorted(ground, key=lambda item: item['y_min_mm']),
		}


def main():
	parser = argparse.ArgumentParser(description=__doc__)
	parser.add_argument('board', type=Path)
	parser.add_argument('--cut-y', type=float, required=True, help='absolute KiCad Y coordinate in mm')
	args = parser.parse_args()
	print(json.dumps(inspect(args.board.resolve(strict=True), args.cut_y), indent=2, sort_keys=True))


if __name__ == '__main__':
	main()

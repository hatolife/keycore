#!/usr/bin/env python3
"""作業チケット一覧を生成・検査する。"""
import argparse
import json
from pathlib import Path
import re
import sys

STATES = ('未着手', '作業中', '完了')


def load_milestones(directory, rows):
	# 定義とチケットの所属を一元管理し、全件の所属を検証する。
	def unique_object(pairs):
		result = {}
		for key, value in pairs:
			if key in result:
				raise ValueError(f'duplicate milestone JSON key: {key}')
			result[key] = value
		return result

	data = json.loads((directory / 'milestones.json').read_text(encoding='utf-8'), object_pairs_hook=unique_object)
	if not isinstance(data, dict) or set(data) != {'milestones', 'tickets'}:
		raise ValueError('invalid milestone manifest')
	definitions, assignments = data['milestones'], data['tickets']
	if not isinstance(definitions, list) or not definitions or not isinstance(assignments, dict):
		raise ValueError('invalid milestone definitions or assignments')
	known = []
	for item in definitions:
		if not isinstance(item, dict) or set(item) != {'id', 'title', 'description'} or any(not isinstance(value, str) or not value.strip() or '\n' in value or '\r' in value for value in item.values()):
			raise ValueError('invalid milestone definition')
		if not re.fullmatch(r'[A-Z][0-9]*', item['id']) or item['id'] in known:
			raise ValueError('invalid or duplicate milestone ID')
		known.append(item['id'])
	if set(assignments) != set(rows):
		raise ValueError(f'milestone assignment mismatch: missing={sorted(set(rows) - set(assignments))}, extra={sorted(set(assignments) - set(rows))}')
	for issue_id, values in assignments.items():
		if not isinstance(values, list) or not values or any(not isinstance(value, str) or value not in known for value in values) or len(set(values)) != len(values):
			raise ValueError(f'{issue_id}: invalid milestone assignment')
		assignments[issue_id] = sorted(values, key=known.index)
	return definitions, assignments


def milestone_label(values):
	# A〜Gにまたがる親チケットは短い表記にする。
	if values == list('ABCDEFG'):
		return 'A–G'
	return '/'.join(values)


def render(directory):
	# チケットの先頭にあるタイトル・状態・進捗・親を読み取る。
	rows = {}
	for path in sorted(directory.glob('[0-9][0-9][0-9][0-9]-*.md')):
		issue_id = path.name[:4]
		lines = path.read_text(encoding='utf-8').splitlines()
		if not lines or not lines[0].startswith(f'# {issue_id} '):
			raise ValueError(f'{path.name}: invalid title')
		title = lines[0][7:].strip()
		metadata = []
		for line in lines[1:]:
			if line.startswith(('## ', '- ', '目的:')):
				break
			metadata.append(line)
		states = [line[3:].strip() for line in metadata if line.startswith('状態:')]
		progress = [line[3:].strip() for line in metadata if line.startswith('進捗:')]
		parents = [line for line in metadata if line.startswith('親:')]
		if not title or len(states) != 1 or states[0] not in STATES or len(progress) != 1 or not progress[0] or len(parents) > 1 or issue_id in rows:
			raise ValueError(f'{path.name}: invalid or duplicate metadata')
		parent = None
		if parents:
			match = re.fullmatch(r'親:\s*\[(\d{4})[^\]]*\]\((\d{4}-[^/()]+\.md)\)', parents[0])
			if not match or match[1] != match[2][:4]:
				raise ValueError(f'{path.name}: invalid parent')
			parent = (match[1], match[2])
		rows[issue_id] = (path.name, title, states[0], progress[0], parent)
	if not rows:
		raise ValueError('no tickets found')
	for issue_id, (_, _, _, _, parent) in rows.items():
		seen = {issue_id}
		while parent:
			pid, filename = parent
			if pid in seen or pid not in rows or rows[pid][0] != filename:
				raise ValueError(f'{issue_id}: invalid or cyclic parent')
			seen.add(pid)
			parent = rows[pid][4]
	definitions, assignments = load_milestones(directory, rows)
	# Markdownの表を毎回同じ順序・書式で出力する。
	output = ['# 作業チケット一覧', '', '状態は未着手・作業中・完了の3種類。進捗・残作業は別列に記載する。ホスト試験完了と実機試験完了は区別する。詳細は各チケットを参照。', '', '## マイルストーン', '', 'A〜Gは初期開発の従来分類。M4はRP2040、M5はRP2350の追加能力、M6は両MCU単体で実現困難な範囲。所属は複数指定可能であり、完了状態とは別。実機試験は0064に集約する。詳細は[ロードマップ](../docs/roadmap.md)。', '', '| ID | マイルストーン | 目標 |', '|---|---|---|']
	for item in definitions:
		title = item['title'].replace('|', r'\|')
		description = item['description'].replace('|', r'\|')
		output.append(f"| {item['id']} | {title} | {description} |")
	output.extend(['', '## チケット一覧', '', 'M = マイルストーン。複数所属は / で区切る。A–GはA〜Gすべて。定義と所属は milestones.json で管理する。', '', '| ID | M | タイトル | 状態 | 進捗・残作業 | 親 |', '|---|:---:|---|---|---|---|'])
	for issue_id, (filename, title, state, progress, parent) in sorted(rows.items()):
		title = title.replace('|', r'\|')
		progress = progress.replace('|', r'\|')
		parent_link = '—'
		if parent:
			parent_link = f'[{parent[0]}]({parent[1]})'
		output.append(f'| [{issue_id}]({filename}) | {milestone_label(assignments[issue_id])} | {title} | {state} | {progress} | {parent_link} |')
	return '\n'.join(output) + '\n'


def main():
	parser = argparse.ArgumentParser(description=__doc__)
	parser.add_argument('--check', action='store_true')
	parser.add_argument('--directory', type=Path, default=Path(__file__).resolve().parent.parent / 'issue')
	args = parser.parse_args()
	try:
		content = render(args.directory)
		path = args.directory / 'README.md'
		if args.check:
			if not path.exists() or path.read_text(encoding='utf-8') != content:
				print('issue/README.md is outdated', file=sys.stderr)
				return 1
		else:
			path.write_text(content, encoding='utf-8')
	except (OSError, ValueError) as error:
		print(error, file=sys.stderr)
		return 1
	return 0


if __name__ == '__main__':
	sys.exit(main())

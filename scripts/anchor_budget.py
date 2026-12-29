#!/usr/bin/env python3
"""独立アンカーの資源別更新予算を整数で試算する。"""
import argparse


def budget(days, daily, costs, limits, reserve):
	if days <= 0 or len(daily) != 4 or any(n < 0 for n in daily) or not sum(daily):
		raise ValueError('期間と合計負荷は正数、各負荷は非負で指定してください。')
	if len(costs) != 3 or len(limits) != 3 or any(n <= 0 for n in costs) or any(n < 0 for n in limits):
		raise ValueError('資源ごとに正の消費量と非負の残数を指定してください。')
	if not 0 <= reserve < 100:
		raise ValueError('予備率は0〜99%で指定してください。')
	result = {}
	for name, cost, limit in zip(('counter', 'tag', 'flash'), costs, limits):
		per_day = sum(daily) * cost
		usable = limit * (100 - reserve) // 100
		result[name] = (per_day * days, usable, usable // per_day)
	return result


def main():
	parser = argparse.ArgumentParser(description=__doc__)
	parser.add_argument('--days', type=int, required=True)
	parser.add_argument('--daily', nargs=4, type=int, required=True, metavar=('HOTP', 'FAIL', 'VAULT', 'RETRY'))
	for option in ('--costs', '--limits'):
		parser.add_argument(option, nargs=3, type=int, required=True, metavar=('COUNTER', 'TAG', 'FLASH'))
	parser.add_argument('--reserve', type=int, required=True)
	args = parser.parse_args()
	try:
		rows = budget(args.days, args.daily, args.costs, args.limits, args.reserve)
	except ValueError as error:
		parser.error(str(error))
	for name, (required, usable, days) in rows.items():
		print(f'{name}: required={required} usable={usable} days={days}')
	return int(any(required > usable for required, usable, _ in rows.values()))


if __name__ == '__main__':
	raise SystemExit(main())

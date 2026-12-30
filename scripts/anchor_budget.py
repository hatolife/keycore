#!/usr/bin/env python3
"""独立アンカーの資源別更新予算を整数で試算する。"""
import argparse


def budget(days, daily, costs, limits, reserve, *, successes=0, assertions=0, keep_last=False):
	if days <= 0 or len(daily) != 4 or any(n < 0 for n in (*daily, successes, assertions)) or not (sum(daily) + successes + assertions):
		raise ValueError('期間と合計負荷は正数、各負荷は非負で指定してください。')
	if len(costs) != 3 or len(limits) != 3 or any(n <= 0 for n in costs) or any(n < 0 for n in limits):
		raise ValueError('資源ごとに正の消費量と非負の残数を指定してください。')
	if not 0 <= reserve < 100:
		raise ValueError('予備率は0〜99%で指定してください。')
	result = {}
	for name, cost, limit in zip(('counter', 'tag', 'flash'), costs, limits):
		# 所有者照合の成功時には予約と残数復元がそれぞれ1回の確定を要する。
		per_day = (sum(daily) + 2 * successes + assertions) * cost
		usable = limit * (100 - reserve) // 100
		if keep_last:
			# 全資源に1確定分の余裕を残す。予備率ですでに確保できていれば二重に引かない。
			usable = min(usable, max(0, limit - cost))
		result[name] = (per_day * days, usable, usable // per_day)
	return result


def main():
	parser = argparse.ArgumentParser(description=__doc__)
	parser.add_argument('--days', type=int, required=True)
	parser.add_argument('--daily', nargs=4, type=int, required=True, metavar=('HOTP', 'FAIL', 'VAULT', 'RETRY'))
	parser.add_argument('--successes', type=int, default=0, help='日次の所有者照合成功数（各2確定）')
	parser.add_argument('--assertions', type=int, default=0, help='日次の署名用の確定数（確定後に中断した分も含む）')
	parser.add_argument('--keep-last', action='store_true', help='独立アンカー用に最後の1確定分を残す')
	for option in ('--costs', '--limits'):
		parser.add_argument(option, nargs=3, type=int, required=True, metavar=('COUNTER', 'TAG', 'FLASH'))
	parser.add_argument('--reserve', type=int, required=True)
	args = parser.parse_args()
	try:
		rows = budget(args.days, args.daily, args.costs, args.limits, args.reserve,
			successes=args.successes, assertions=args.assertions, keep_last=args.keep_last)
	except ValueError as error:
		parser.error(str(error))
	for name, (required, usable, days) in rows.items():
		print(f'{name}: required={required} usable={usable} days={days}')
	return int(any(required > usable for required, usable, _ in rows.values()))


if __name__ == '__main__':
	raise SystemExit(main())

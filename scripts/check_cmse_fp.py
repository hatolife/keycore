"""Arm GNU 14のM33隔離ビルドを対象に、FP命令とNS呼出し時の状態保護を検査する。"""
import argparse
import re
import subprocess

# libgccの __gnu_cmse_nonsecure_call。条件付きの状態復元とCVE-2021-35465対策を含む。
HELPER = '__gnu_cmse_nonsecure_call'
SAVE = ('ec2d 0a00', 'f384 8800', '4625', '4626', '47a4', 'f3ef 8514', 'f015 0f08',
	'bf18', 'eeb0 0a40', 'ec3d 0a00')


def audit(image, secure):
	output = subprocess.check_output(['arm-none-eabi-objdump', '-d', image], text=True)
	current = None
	found = []
	code = 0
	for line in output.splitlines():
		header = re.fullmatch(r'[\da-f]+ <(.+)>:', line)
		if header:
			current = header[1]
			continue
		match = re.match(r'^\s*([\da-f]+):\t([\da-f]{4}(?: [\da-f]{4})?) *\t(\S+)', line)
		if not match:
			continue
		address, raw, op = match.groups()
		code += 1
		if secure and current == HELPER and (0 < len(found) < len(SAVE) or (not found and op == 'vlstm')):
			if raw != SAVE[len(found)] or (found and int(address,16) != found[-1]):
				raise ValueError(f'{image}: unexpected CMSE state sequence at {address}')
			found.append(int(address,16) + (4 if ' ' in raw else 2))
		elif op.startswith(('v', 'blxns', 'mcr', 'mrc', 'cdp', 'ldc', 'stc')):
			raise ValueError(f'{image}: unexpected coprocessor or NS call at {address}')
	if not code or (secure and len(found) != len(SAVE)):
		raise ValueError(f'{image}: missing code or incomplete CMSE state sequence')


if __name__ == '__main__':
	parser = argparse.ArgumentParser(description=__doc__)
	parser.add_argument('--secure', required=True)
	parser.add_argument('ordinary_or_library', nargs='+')
	args = parser.parse_args()
	audit(args.secure, True)
	for path in args.ordinary_or_library:
		audit(path, False)

# C++の製品コーデックとPythonで同じ合成画像を検証する。
import subprocess
import sys

from test_history_backup_document import fixture, malformed, compact_fixture, malformed_compact


def main():
	compact = len(sys.argv)==3 and sys.argv[2]=="--compact"
	if compact:
		whole,single = compact_fixture()
	else:
		_, whole, single = fixture()
	def verify(mode, data, expected):
		result = subprocess.run([sys.argv[1], mode], input=data, capture_output=True, timeout=10)
		assert result.returncode == (1 if expected is None else 0), (mode, result.returncode, result.stderr)
		assert result.stdout == (b'' if expected is None else expected), mode
	verify('whole', whole, single)
	verify('single', single, single)
	for bad in (malformed_compact(whole) if compact else malformed(whole)):
		verify('whole', bad, None)
	for bad in (whole[:-1], whole+b'\0', single):
		verify('whole', bad, None)
	for offset,value in ((3,1 if compact else 2),(4,0),(8,1),(12,1),(16,0),(20,2),(21,33),(24,0xff),(len(single)-1,1)):
		bad = bytearray(single)
		bad[offset] = value
		verify('single', bytes(bad), None)
	if compact:
		whole,single = compact_fixture(True)
		verify('whole', whole, single)
		verify('single', single, single)
	print('Native KCH/KCE interoperability PASS')


if __name__ == '__main__':
	main()

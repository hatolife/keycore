import os
from pathlib import Path
import shutil
import subprocess
import tempfile
import unittest

ROOT = Path(__file__).resolve().parents[1]


class InitialEnvironmentTest(unittest.TestCase):
	def setUp(self):
		self.temp = tempfile.TemporaryDirectory()
		self.addCleanup(self.temp.cleanup)
		self.root = Path(self.temp.name)
		(self.root/'scripts').mkdir()
		(self.root/'bin').mkdir()
		shutil.copy(ROOT/'scripts/check-initial-environment.sh', self.root/'scripts/check-initial-environment.sh')
		subprocess.run(['git','init','-q',str(self.root)], check=True)
		subprocess.run(['git','-C',str(self.root),'-c','user.name=Fixture','-c','user.email=fixture@example.invalid','commit','--allow-empty','-qm','fixture'], check=True)
		self.write('bin/cmake', '#!/bin/sh\nexit "${MOCK_CMAKE_EXIT:-0}"\n')
		self.write('bin/python3', '#!/bin/sh\n[ "$3" = --case ] && [ "$4" = origin ] || exit 2\nexit "${MOCK_ORIGIN_EXIT:-0}"\n')
		# WSL判定とビルドだけを模擬する。実WSLの受入結果ではない。
		self.write('bin/grep', '#!/bin/sh\n[ "$*" = "-qi microsoft /proc/sys/kernel/osrelease" ] || exit 2\n[ "${MOCK_WSL:-0}" = 1 ]\n')
		self.write('scripts/build-wsl.sh', '''#!/bin/sh
set -eu
[ "${MOCK_BUILD_FAIL:-}" != "$1" ] || exit 7
case "$1" in basic) count=5 ;; all) count=13 ;; *) exit 2 ;; esac
out=build/uf2/mock-$1
mkdir -p "$out"
i=0
while [ "$i" -lt "$count" ]; do
	printf 'mock UF2 %s\\n' "$i" > "$out/$i.uf2"
	i=$((i+1))
done
(cd "$out" && sha256sum ./*.uf2 > SHA256SUMS)
git rev-parse HEAD > "$out/keycore-commit.txt"
printf 'mock\\n' > "$out/source-paths.tsv"
if [ "${MOCK_CORRUPT:-}" = "$1" ]; then printf corrupt > "$out/0.uf2"; fi
if [ "${MOCK_OMIT:-}" = "$1" ]; then sed -i '$d' "$out/SHA256SUMS"; fi
if [ "${MOCK_STALE:-}" = "$1" ]; then exit 0; fi
ln -sfnT "mock-$1" build/uf2/latest
''')
		self.env = dict(os.environ, PATH=str(self.root/'bin')+os.pathsep+os.environ['PATH'])

	def write(self, path, text):
		p = self.root/path
		p.write_text(text, encoding='utf-8')
		p.chmod(0o755)

	def run_check(self, mode, expected_exit, **env):
		result = subprocess.run(['sh', 'scripts/check-initial-environment.sh', mode], cwd=self.root, env=dict(self.env, **env), text=True, capture_output=True)
		self.assertEqual(result.returncode, expected_exit, result.stdout+result.stderr)
		outputs = list((self.root/'build').glob('initial-acceptance.*'))
		self.assertEqual(len(outputs), 1)
		out = outputs[0]
		return out, [line.split('\t') for line in (out/'results.tsv').read_text().splitlines()[1:]]

	def test_non_wsl(self):
		_, rows = self.run_check('wsl', 1, MOCK_WSL='0')
		self.assertEqual(rows, [['wsl-basic','BLOCKED','1'], ['wsl-all','BLOCKED','1']])

	def test_origin_failure_does_not_stop_wsl(self):
		out, rows = self.run_check('all', 1, MOCK_WSL='1', MOCK_ORIGIN_EXIT='4')
		self.assertEqual(rows, [['manager-origin','FAIL','4'], ['wsl-basic','PASS','0'], ['wsl-all','PASS','0']])
		self.assertEqual(len((out/'basic-SHA256SUMS').read_text().splitlines()), 5)
		self.assertEqual(len((out/'all-SHA256SUMS').read_text().splitlines()), 13)
		self.assertEqual((out/'manager-origin.exit').read_text(), '4\n')

	def test_origin_success(self):
		_, rows = self.run_check('origin', 0)
		self.assertEqual(rows, [['manager-origin','PASS','0']])

	def test_build_failure_blocks_all(self):
		_, rows = self.run_check('wsl', 1, MOCK_WSL='1', MOCK_BUILD_FAIL='basic')
		self.assertEqual(rows, [['wsl-basic','FAIL','7'], ['wsl-all','BLOCKED','1']])

	def test_invalid_hash(self):
		_, rows = self.run_check('wsl', 1, MOCK_WSL='1', MOCK_CORRUPT='all')
		self.assertEqual(rows, [['wsl-basic','PASS','0'], ['wsl-all','FAIL','1']])

	def test_incomplete_manifest(self):
		_, rows = self.run_check('wsl', 1, MOCK_WSL='1', MOCK_OMIT='all')
		self.assertEqual(rows, [['wsl-basic','PASS','0'], ['wsl-all','FAIL','1']])

	def test_stale_latest(self):
		_, rows = self.run_check('wsl', 1, MOCK_WSL='1', MOCK_STALE='all')
		self.assertEqual(rows, [['wsl-basic','PASS','0'], ['wsl-all','FAIL','1']])


if __name__ == '__main__':
	unittest.main()

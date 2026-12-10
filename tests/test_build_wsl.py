import hashlib
import os
from pathlib import Path
import shutil
import subprocess
import tempfile
import unittest

ROOT = Path(__file__).resolve().parents[1]


class BuildWslTest(unittest.TestCase):
	def setUp(self):
		self.temp = tempfile.TemporaryDirectory()
		self.addCleanup(self.temp.cleanup)
		self.root = Path(self.temp.name)
		(self.root/'scripts').mkdir()
		(self.root/'fake-bin').mkdir()
		shutil.copy(ROOT/'scripts/build-wsl.sh', self.root/'scripts/build-wsl.sh')
		shutil.copy(ROOT/'scripts/build-ss44-m4.sh', self.root/'scripts/build-ss44-m4.sh')
		self.write('scripts/upstream-lock.sh', '')
		self.write('scripts/fetch-upstream.sh', '#!/bin/sh\nexit 0\n')
		self.write('scripts/reserve-keymap-flash.py', '''import sys
from pathlib import Path
if sys.argv[2] == '--compact-history':
    assert len(sys.argv) == 5 and sys.argv[1] == 'verify-history48-update'
    assert Path(sys.argv[3]).read_text() in ('m4', 'm4-memory')
    assert Path(sys.argv[4]).read_text() == '{}'
else:
    assert len(sys.argv) == 4
''')
		self.write('scripts/firmware-size.py', '''import sys
from pathlib import Path
assert len(sys.argv) == 6 and sys.argv[2:5] == ['--profile', 'history48', '--output']
assert Path(sys.argv[1]).read_text() in ('m4', 'm4-memory')
Path(sys.argv[5]).write_text('mock size')
''')
		self.write('scripts/elf-size.py', '''import os, sys
from pathlib import Path
assert len(sys.argv) == 7 and sys.argv[2:4] == ['--require-runtime-stacks', '--match-history48-uf2'] and sys.argv[5] == '--output'
assert Path(sys.argv[1]).read_text() == 'mock elf'
assert Path(sys.argv[4]).read_text() in ('m4', 'm4-memory')
if os.environ.get('MOCK_MIXED_FIRMWARE') == '1':
    sys.exit('UF2 load bytes do not match ELF')
Path(sys.argv[6]).write_text('mock elf report')
''')
		self.write('fake-bin/cmake', '''#!/bin/sh
set -eu
case "$1" in
--version) echo mock-cmake ;;
--install)
	case "$2" in
	build/picotool) mkdir -p build/picotool-install/bin; printf '#!/bin/sh\\nexit 0\\n' > build/picotool-install/bin/picotool; chmod +x build/picotool-install/bin/picotool ;;
	build/pioasm) mkdir -p build/pioasm-install/bin build/pioasm-install/lib/cmake/pioasm; touch build/pioasm-install/bin/pioasm build/pioasm-install/lib/cmake/pioasm/pioasmConfig.cmake; chmod +x build/pioasm-install/bin/pioasm ;;
	esac ;;
--build)
	case "$2" in
	build/ss44-slave) mkdir -p "$2"; printf slave > "$2/ss44_slave.uf2" ;;
	build/pico-split) mkdir -p "$2"; printf master > "$2/pico_split_master.uf2"; printf slave > "$2/pico_split_slave.uf2" ;;
	esac ;;
esac
''', executable=True)
		for tool in ('arm-none-eabi-gcc','arm-none-eabi-g++'):
			self.write('fake-bin/'+tool, '#!/bin/sh\necho mock-arm\n', executable=True)
		self.write('scripts/build-auth.sh', '''#!/bin/sh
set -eu
[ "${KEYCORE_RUNTIME_STACK_EVALUATION:-0}" = 0 ]
[ "${KEYCORE_RUNTIME_MEMORY_EVALUATION:-0}" = 0 ]
[ "${KEYCORE_STACK_USAGE_REPORT:-0}" = 0 ]
if [ "${MOCK_FAIL:-0}" = 1 ]; then exit 7; fi
name=pico-$1
if [ -n "${KEYCORE_BOARD_DIR:-}" ]; then name=external-waveshare_rp2040_zero-integrated; fi
if [ "${KEYCORE_SS44_UNIFIED:-0}" = 1 ]; then name=$name-unified; fi
if [ "${KEYCORE_PICO_FIDO_LOCAL_PRESENCE:-0}" = 1 ]; then [ "$name" = pico-integrated ]; name=$name-local-presence; fi
if [ "${KEYCORE_MANAGER_NCM_PREVIEW:-0}" = 1 ]; then name=$name-entropy-evaluation-manager-ncm-preview; fi
if [ "${KEYCORE_RESERVE_KEYMAP_FLASH:-0}" = 1 ]; then name=$name-reserved; fi
if [ "${KEYCORE_SPLIT_RAW_EVIDENCE:-0}" = 1 ]; then name=$name-split-v2; fi
if [ "${KEYCORE_SS44_HISTORY48_PREVIEW:-0}" = 1 ]; then name=$name-ram-restore-approval-save-tap-dance-history48; fi
mkdir -p "build/$name"
printf '%s' "$name" > "build/$name/pico_fido.uf2"
''')
		self.write('scripts/build-ss44-initial.sh', '''#!/bin/sh
set -eu
[ "${KEYCORE_PICO_FIDO_LOCAL_PRESENCE:-0}" = 0 ]
if [ "${KEYCORE_SS44_COMPACT_HISTORY_PREVIEW:-0}" = 1 ]; then
	[ "$KEYCORE_SS44_NKRO_PREVIEW" = 1 ] && [ "$KEYCORE_SS44_COMBO_MACRO_PREVIEW" = 1 ] && [ "$KEYCORE_SS44_ONE_SHOT_OVERRIDE_PREVIEW" = 1 ] && [ "$KEYCORE_RUNTIME_STACK_EVALUATION" = 1 ] && [ "$KEYCORE_STACK_USAGE_REPORT" = 1 ] || exit 1
	[ "${MOCK_FAIL:-0}" = 0 ] || exit 7
	suffix=
	payload=m4
	case "${KEYCORE_RUNTIME_MEMORY_EVALUATION:-0}" in 0) ;; 1) suffix=-memory-evaluation; payload=m4-memory ;; *) exit 2 ;; esac
	name="external-waveshare_rp2040_zero-integrated-unified-nkro-combo-macro-one-shot-override-compact-history-stack16-8$suffix-reserved-split-v2-ram-restore-approval-save-operation-tap-dance-history48-local-presence-manager-ncm"
	mkdir -p "build/$name"
	printf '%s' "$payload" > "build/$name/pico_fido.uf2"
	if [ "${MOCK_BAD_MANIFEST:-0}" = 1 ]; then
		printf bad > "build/$name/history48-manifest.json"
	else
		printf '{}' > "build/$name/history48-manifest.json"
	fi
	printf 'mock size' > "build/$name/size.json"
	git rev-parse HEAD > "build/$name/keycore-commit.txt"
	if [ "${MOCK_BAD_REVISION:-0}" = 1 ]; then printf stale > "build/$name/keycore-commit.txt"; fi
	if [ "${MOCK_MISSING_REVISION:-0}" = 1 ]; then rm "build/$name/keycore-commit.txt"; fi
	if [ "${MOCK_BAD_SIZE:-0}" = 1 ]; then printf bad > "build/$name/size.json"; fi
	if [ "${MOCK_CHANGED_HEAD:-0}" = 1 ]; then git -c user.name=Fixture -c user.email=fixture@example.invalid commit --allow-empty -qm concurrent; fi
	printf 'mock elf report' > "build/$name/elf-size.json"
	printf 'mock stack usage' > "build/$name/stack-usage.json"
	printf 'mock revisions' > "build/$name/source-revisions.txt"
	if [ "$payload" = m4-memory ]; then
		elf=runtime-memory.elf
		printf 'mock link hooks' > "build/$name/runtime-memory-sbrk.txt"
	else
		elf=firmware.elf
	fi
	printf 'mock elf' > "build/$name/$elf"
	if [ "${MOCK_BAD_REPORT:-0}" = 1 ]; then printf bad > "build/$name/elf-size.json"; fi
	if [ "${MOCK_MISSING_ELF:-0}" = 1 ]; then rm "build/$name/$elf"; fi
else
	[ "${KEYCORE_RUNTIME_MEMORY_EVALUATION:-0}" = 0 ]
	name=external-waveshare_rp2040_zero-integrated-unified-reserved-split-v2-ram-restore-approval-save-operation-tap-dance-history48-local-presence-manager-ncm
	mkdir -p "build/$name"
	printf initial > "build/$name/pico_fido.uf2"
fi
''')
		subprocess.run(['git','init','-q',str(self.root)], check=True)
		subprocess.run(['git','-C',str(self.root),'-c','user.name=Fixture','-c','user.email=fixture@example.invalid','commit','--allow-empty','-qm','fixture'], check=True)
		self.env = dict(os.environ, PATH=str(self.root/'fake-bin')+os.pathsep+os.environ['PATH'], KEYCORE_PICO_FIDO_LOCAL_PRESENCE='1', KEYCORE_RUNTIME_STACK_EVALUATION='1', KEYCORE_RUNTIME_MEMORY_EVALUATION='1', KEYCORE_STACK_USAGE_REPORT='1')

	def write(self, path, content, executable=False):
		p = self.root/path
		p.write_text(content, encoding='utf-8')
		if executable: p.chmod(0o755)

	def run_build(self, *args, **kwargs):
		return subprocess.run(['sh',str(self.root/'scripts/build-wsl.sh'),'--repo',str(self.root),*args], cwd=self.root, env=self.env, text=True, capture_output=True, **kwargs)

	def verify(self, count):
		latest = self.root/'build/uf2/latest'
		self.assertTrue(latest.is_symlink())
		files = sorted(latest.glob('*.uf2'))
		self.assertEqual(len(files), count)
		sums = dict(line.split('  ')[::-1] for line in (latest/'SHA256SUMS').read_text().splitlines())
		for f in files: self.assertEqual(hashlib.sha256(f.read_bytes()).hexdigest(), sums['./'+f.name])
		return latest

	def test_archive_in_parent_repository(self):
		archive = self.root/'archive'
		shutil.copytree(self.root/'scripts', archive/'scripts')
		result = subprocess.run(['sh', str(archive/'scripts/build-wsl.sh'), '--repo', str(archive), 'm4'], cwd=archive, env=self.env, text=True, capture_output=True)
		self.assertNotEqual(result.returncode, 0)
		self.assertIn('Not a KeyCore Git worktree root', result.stderr)
		self.assertFalse((archive/'build').exists())

	def test_basic_and_failure(self):
		result = self.run_build('basic')
		self.assertEqual(result.returncode, 0, result.stdout+result.stderr)
		latest = self.verify(5)
		self.assertFalse((latest/'keycore-pico-local-presence-evaluation.uf2').exists())
		before = latest.resolve()
		self.env['MOCK_FAIL']='1'
		self.assertNotEqual(self.run_build('basic').returncode,0)
		self.assertEqual(latest.resolve(),before)
		self.assertEqual(self.run_build('setup').returncode,0)
		self.assertEqual(latest.resolve(),before)

	def test_all(self):
		result = self.run_build('all')
		self.assertEqual(result.returncode,0,result.stdout+result.stderr)
		latest = self.verify(13)
		self.assertEqual((latest/'keycore-pico-local-presence-evaluation.uf2').read_text(),'pico-integrated-local-presence')
		self.assertTrue((latest/'keycore-ss44-initial-unified-evaluation.uf2').is_file())

	def verify_m4_reports(self, latest, memory=False):
		expected = {'history48-manifest.json', 'size.json', 'elf-size.json', 'stack-usage.json', 'source-revisions.txt'}
		if memory: expected |= {'runtime-memory.elf', 'runtime-memory-sbrk.txt'}
		else: expected.add('firmware.elf')
		files = {p.name for p in latest.iterdir() if p.is_file() and p.suffix != '.uf2'}
		self.assertEqual(files, expected | {'SHA256SUMS', 'keycore-commit.txt', 'keycore-worktree-status.txt', 'source-paths.tsv'})
		entries = dict(line.split('  ')[::-1] for line in (latest/'SHA256SUMS').read_text().splitlines())
		self.assertEqual(set(entries), {'./'+name for name in expected} | {'./'+p.name for p in latest.glob('*.uf2')})
		paths = dict(line.split('\t') for line in (latest/'source-paths.tsv').read_text().splitlines())
		for name in expected:
			self.assertEqual((latest/name).read_bytes(), (self.root/paths[name]).read_bytes())
		subprocess.run(['sha256sum','-c','SHA256SUMS'],cwd=latest,check=True,capture_output=True)

	def test_m4(self):
		result = self.run_build('m4')
		self.assertEqual(result.returncode,0,result.stdout+result.stderr)
		latest = self.verify(1)
		self.assertEqual((latest/'keycore-ss44-m4-unified-evaluation.uf2').read_text(),'m4')
		self.verify_m4_reports(latest)
		self.assertEqual((latest/'history48-manifest.json').read_text(),'{}')
		subprocess.run(['sha256sum','-c','SHA256SUMS'],cwd=latest,check=True,capture_output=True)
		self.assertFalse((self.root/'build/pico-minimal').exists())
		before = latest.resolve()
		self.env['MOCK_FAIL']='1'
		self.assertEqual(self.run_build('m4').returncode,7)
		self.assertEqual(latest.resolve(),before)

	def test_m4_memory(self):
		result = self.run_build('m4-memory')
		self.assertEqual(result.returncode,0,result.stdout+result.stderr)
		latest = self.verify(1)
		self.assertEqual((latest/'keycore-ss44-m4-unified-memory-evaluation.uf2').read_text(),'m4-memory')
		self.verify_m4_reports(latest, memory=True)
		self.assertEqual((latest/'history48-manifest.json').read_text(),'{}')
		subprocess.run(['sha256sum','-c','SHA256SUMS'],cwd=latest,check=True,capture_output=True)
		before = latest.resolve()
		self.env['MOCK_BAD_MANIFEST']='1'
		# 集約先の衝突ではなくmanifestの検証で失敗することを確認する。
		self.write('fake-bin/date', '#!/bin/sh\necho 20990101-000000\n', executable=True)
		result = self.run_build('m4-memory')
		self.assertNotEqual(result.returncode,0)
		self.assertIn('AssertionError',result.stderr)
		self.assertEqual(latest.resolve(),before)
		self.assertFalse(list((self.root/'build/uf2').glob('.pending.*')))

	def test_m4_missing_or_inconsistent_report(self):
		result = self.run_build('m4-memory')
		self.assertEqual(result.returncode,0,result.stdout+result.stderr)
		latest = self.verify(1)
		before = latest.resolve()
		self.write('fake-bin/date', '#!/bin/sh\necho 20990101-000000\n', executable=True)
		for mode in ('m4','m4-memory'):
			for option, message in [('MOCK_MISSING_ELF','Missing or empty M4 report'),('MOCK_BAD_REPORT','M4 ELF report mismatch'),('MOCK_MIXED_FIRMWARE','UF2 load bytes do not match ELF')]:
				with self.subTest(mode=mode,option=option):
					self.env[option]='1'
					result = self.run_build(mode)
					del self.env[option]
					self.assertNotEqual(result.returncode,0)
					self.assertIn(message,result.stderr)
					self.assertEqual(latest.resolve(),before)
					self.assertFalse(list((self.root/'build/uf2').glob('.pending.*')))

	def test_m4_rejects_stale_or_inconsistent_output(self):
		result = self.run_build('m4')
		self.assertEqual(result.returncode,0,result.stdout+result.stderr)
		latest = self.verify(1)
		before = latest.resolve()
		self.write('fake-bin/date', '#!/bin/sh\necho 20990101-000000\n', executable=True)
		for mode in ('m4','m4-memory'):
			for option, message in [('MOCK_BAD_REVISION','M4 build revision mismatch'),('MOCK_MISSING_REVISION','Missing M4 build revision'),('MOCK_BAD_SIZE','M4 UF2 size report mismatch'),('MOCK_CHANGED_HEAD','KeyCore revision changed during build')]:
				with self.subTest(mode=mode,option=option):
					self.env[option]='1'
					result = self.run_build(mode)
					del self.env[option]
					self.assertNotEqual(result.returncode,0)
					self.assertIn(message,result.stderr)
					self.assertEqual(latest.resolve(),before)
					self.assertFalse(list((self.root/'build/uf2').glob('.pending.*')))


if __name__ == '__main__':
	unittest.main()

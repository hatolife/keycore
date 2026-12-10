import fcntl
import json
import os
from pathlib import Path
import shutil
import subprocess
import tempfile
import unittest

from test_flash_reservation import MODULE, block

ROOT = Path(__file__).resolve().parents[1]


class BuildSs44InitialTest(unittest.TestCase):
	def test_concurrent_same_profile_build_leaves_current_outputs_untouched(self):
		for compact in (False, True):
			with self.subTest(compact=compact), tempfile.TemporaryDirectory() as directory:
				root = Path(directory)
				(root/'scripts').mkdir()
				shutil.copy(ROOT/'scripts/build-ss44-initial.sh', root/'scripts')
				(root/'scripts/build-auth.sh').write_text('exit 41\n')
				(root/'scripts/reserve-keymap-flash.py').write_text('raise SystemExit(42)\n')
				out = root/('build/external-waveshare_rp2040_zero-integrated-unified' +
					('-compact-history' if compact else '') +
					'-reserved-split-v2-ram-restore-approval-save-operation-tap-dance-history48-local-presence-manager-ncm')
				out.mkdir(parents=True)
				names = ('pico_fido.uf2', 'history48-manifest.json', 'keycore-commit.txt', 'SHA256SUMS')
				for name in names:
					(out/name).write_bytes(name.encode())
				env = dict(os.environ, KEYCORE_SS44_NKRO_PREVIEW='0', KEYCORE_SS44_COMBO_MACRO_PREVIEW='0',
					KEYCORE_SS44_ONE_SHOT_OVERRIDE_PREVIEW='0', KEYCORE_SS44_COMPACT_HISTORY_PREVIEW=str(int(compact)),
					KEYCORE_RUNTIME_STACK_EVALUATION='0', KEYCORE_RUNTIME_MEMORY_EVALUATION='0')
				command = ['sh', str(root/'scripts/build-ss44-initial.sh')]
				fd = os.open(out, os.O_RDONLY | os.O_DIRECTORY)
				try:
					fcntl.flock(fd, fcntl.LOCK_EX)
					result = subprocess.run(command, cwd=root, env=env, text=True, capture_output=True, timeout=5)
					self.assertNotEqual(result.returncode, 0)
					self.assertIn('Another SS44 build is using this output directory', result.stderr)
					for name in names:
						self.assertEqual((out/name).read_bytes(), name.encode())
				finally:
					os.close(fd)
				result = subprocess.run(command, cwd=root, env=env, capture_output=True, timeout=5)
				self.assertEqual(result.returncode, 41)
				self.assertTrue(all(not (out/name).exists() for name in names))

	def test_never_stamps_stale_generation(self):
		for compact in (False, True):
			for written in ('none', 'uf2', 'manifest', 'both'):
				with self.subTest(compact=compact, written=written), tempfile.TemporaryDirectory() as directory:
					root = Path(directory)
					(root/'scripts').mkdir()
					for name in ('build-ss44-initial.sh', 'reserve-keymap-flash.py'):
						shutil.copy(ROOT/'scripts'/name, root/'scripts')
					subprocess.run(['git', 'init', '-q', directory], check=True)
					subprocess.run(['git', '-C', directory, '-c', 'user.name=Fixture', '-c', 'user.email=fixture@example.invalid',
						'commit', '--allow-empty', '-qm', 'fixture'], check=True)
					out = root/('build/external-waveshare_rp2040_zero-integrated-unified' +
						('-compact-history' if compact else '') +
						'-reserved-split-v2-ram-restore-approval-save-operation-tap-dance-history48-local-presence-manager-ncm')
					out.mkdir(parents=True)
					uf2 = out/'pico_fido.uf2'
					manifest = out/'history48-manifest.json'
					image = block(MODULE.BASE)
					uf2.write_bytes(image)
					manifest.write_text(json.dumps(MODULE.history48_manifest(image, compact)))
					# The previous pair is valid, so digest/layout checks alone cannot distinguish it.
					data = root/'next.uf2'
					data.write_bytes(image)
					meta = root/'next.json'
					meta.write_text(json.dumps(MODULE.history48_manifest(image, compact)))
					(root/'scripts/build-auth.sh').write_text('''#!/bin/sh
set -eu
case "$WRITTEN" in
uf2|both) cp "$ROOT/next.uf2" "$OUT/pico_fido.uf2" ;;
esac
case "$WRITTEN" in
manifest|both) cp "$ROOT/next.json" "$OUT/history48-manifest.json" ;;
esac
''')
					env = dict(os.environ, ROOT=str(root), OUT=str(out), WRITTEN=written, KEYCORE_SS44_NKRO_PREVIEW='0',
						KEYCORE_SS44_COMBO_MACRO_PREVIEW='0', KEYCORE_SS44_ONE_SHOT_OVERRIDE_PREVIEW='0',
						KEYCORE_SS44_COMPACT_HISTORY_PREVIEW=str(int(compact)), KEYCORE_RUNTIME_STACK_EVALUATION='0',
						KEYCORE_RUNTIME_MEMORY_EVALUATION='0')
					result = subprocess.run(['sh', str(root/'scripts/build-ss44-initial.sh')], cwd=root, env=env,
						text=True, capture_output=True)
					self.assertEqual(result.returncode == 0, written == 'both', result.stderr)
					for name in ('keycore-commit.txt', 'SHA256SUMS'):
						self.assertEqual((out/name).exists(), written == 'both')

	def test_revision_provenance(self):
		for compact in (False, True):
			for failure in ('', 'build', 'verify', 'revision', 'no-revision', 'parent-revision'):
				with self.subTest(compact=compact, failure=failure), tempfile.TemporaryDirectory() as directory:
					root = Path(directory)
					if failure == 'parent-revision':
						root = root/'archive'
						root.mkdir()
					(root/'scripts').mkdir()
					shutil.copy(ROOT/'scripts/build-ss44-initial.sh', root/'scripts')
					revision = None
					if failure != 'no-revision':
						subprocess.run(['git', 'init', '-q', directory], check=True)
						commit = ['git', '-C', directory, '-c', 'user.name=Fixture', '-c', 'user.email=fixture@example.invalid', 'commit', '--allow-empty', '-qm']
						subprocess.run(commit+['fixture'], check=True)
						revision = subprocess.check_output(['git', '-C', directory, 'rev-parse', 'HEAD'], text=True)
					suffix = '-nkro-combo-macro-one-shot-override-compact-history-stack16-8' if compact else ''
					out = root/f'build/external-waveshare_rp2040_zero-integrated-unified{suffix}-reserved-split-v2-ram-restore-approval-save-operation-tap-dance-history48-local-presence-manager-ncm'
					out.mkdir(parents=True)
					for name in ('keycore-commit.txt', 'SHA256SUMS'):
						(out/name).write_text('stale\n')
					(root/'scripts/build-auth.sh').write_text('''#!/bin/sh
set -eu
printf new > "$MOCK_OUT/pico_fido.uf2"
case "$MOCK_FAILURE" in
build) exit 7 ;;
revision) git -c user.name=Fixture -c user.email=fixture@example.invalid commit --allow-empty -qm changed ;;
esac
''')
					(root/'scripts/reserve-keymap-flash.py').write_text('import os, sys\nsys.exit(8 if os.environ["MOCK_FAILURE"] == "verify" else 0)\n')
					flag = str(int(compact))
					env = dict(os.environ, MOCK_OUT=str(out), MOCK_FAILURE=failure, KEYCORE_SS44_NKRO_PREVIEW=flag, KEYCORE_SS44_COMBO_MACRO_PREVIEW=flag, KEYCORE_SS44_ONE_SHOT_OVERRIDE_PREVIEW=flag, KEYCORE_SS44_COMPACT_HISTORY_PREVIEW=flag, KEYCORE_RUNTIME_STACK_EVALUATION=flag, KEYCORE_RUNTIME_MEMORY_EVALUATION='0')
					result = subprocess.run(['sh', str(root/'scripts/build-ss44-initial.sh')], cwd=root, env=env, text=True, capture_output=True)
					if failure:
						self.assertNotEqual(result.returncode, 0)
						self.assertFalse((out/'keycore-commit.txt').exists())
						if failure == 'revision': self.assertIn('KeyCore revision changed during build', result.stderr)
						if failure in ('no-revision', 'parent-revision'): self.assertIn('Missing KeyCore build revision', result.stderr)
					else:
						self.assertEqual(result.returncode, 0, result.stderr)
						self.assertEqual((out/'keycore-commit.txt').read_text(), revision)
						subprocess.run(['sha256sum', '-c', 'SHA256SUMS'], cwd=out, check=True, capture_output=True)


if __name__ == '__main__':
	unittest.main()

import os
from pathlib import Path
import shutil
import subprocess
import tempfile
import unittest

ROOT = Path(__file__).resolve().parents[1]


class BuildSs44InitialTest(unittest.TestCase):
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

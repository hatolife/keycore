"""ローカルの相互TLS試験専用。一時ディレクトリでのみ実行する。"""
import runpy
from pathlib import Path
m = runpy.run_path(str(Path(__file__).with_name('test_manager_paired_tls_candidate.py')))
root = Path.cwd()
if any(root.iterdir()):
	raise SystemExit('Expected an empty temporary directory')
for ca in ('ca','other-ca'):
	m['generate_ca'](root,ca)
for name in ('server','registered','unknown','foreign'):
	m['generate_leaf'](root,name,'other-ca' if name=='foreign' else 'ca',name=='server')

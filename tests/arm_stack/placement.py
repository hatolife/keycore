"""0133。AN505試験の同じ処理をRP2350の想定配置で再リンクする。起動用ファイルを生成しない。"""
import os
from pathlib import Path
import re
import struct
import subprocess
import sys
import tempfile

TEST = Path(__file__).resolve().parent
ROOT = TEST.parents[1]
PLATFORM = ROOT / 'keycore/platform/rp2350'
TARGET = ['arm-none-eabi-g++', '-mcpu=cortex-m33', '-mthumb', '-mfloat-abi=softfp', '-mfpu=fpv5-sp-d16',
	'-mfix-cmse-cve-2021-35465', '-std=c++14', '-Os', '-nostdlib', '-ffreestanding', '-fno-exceptions',
	'-fno-rtti', '-fno-unwind-tables', '-fno-asynchronous-unwind-tables', '-fdata-sections', '-ffunction-sections',
	'-Wall', '-Wextra', '-Werror', '-Wl,--fatal-warnings,--gc-sections,--entry=0,--defsym=__trial=1']


def need(ok, what):
	if not ok:
		raise ValueError(what)


def sections(image):
	lines = subprocess.check_output(['arm-none-eabi-objdump', '-h', image], text=True).splitlines()
	result = {}
	for i, line in enumerate(lines):
		if 'ALLOC' not in line:
			continue
		_, name, size, start, load, offset, _ = lines[i-1].split()
		need(name not in result, name)
		result[name] = tuple(int(v,16) for v in (start, size, load, offset)) + (line,)
	return result


def inspect(image, secure, vault):
	areas = sections(image)
	text, end, data, bottom, top = ((0x10000000, 0x10080000, 0x20000000, 0x2003c000, 0x20040000)
		if secure else (0x20040000, 0x20060000, 0x20061100, 0x2007e000, 0x20080000))
	fixed = {'.stack':(bottom,top-bottom)}
	if secure:
		fixed['.gnu.sgstubs'] = (0x100fffe0,32)
		if vault:
			fixed.update({'.simulated':(0x10100000,592*1024), '.owner':(0x10194000,8192)})
	else:
		fixed['.shared'] = (0x20060000,4352)
	need(set(fixed) <= areas.keys() <= set(fixed)|{'.text','.data','.bss'}, 'unknown allocation')
	for name, span in fixed.items():
		need(areas[name][:2]==span, name)
		if name!='.gnu.sgstubs':
			need('LOAD' not in areas[name][4], name+' must not be loaded')
	start, size, load, offset, flags = areas['.text']
	need(start==load==text and 8<size<=end-text and 'READONLY, CODE' in flags, 'invalid code')
	need(struct.unpack_from('<II',image.read_bytes(),offset)==(top,0), 'stack/reset vector')
	used = data
	for name in ('.data','.bss'):
		if name not in areas:
			continue
		addr, length, load, _, flags = areas[name]
		need(used<=addr and addr+length<=bottom and 'CODE' not in flags, name)
		if name=='.data' and secure:
			need(text+size<=load and load+length<=end, 'data outside secure code')
		if name=='.bss':
			need('LOAD' not in flags, 'bss')
		used = addr+length
	return size, used-data, bottom-used


def link(args, image, secure, vault, directory):
	# 再リンクしたELFを照合し、静的領域がちょうど満杯の場合と1 B超過の場合を区別する。
	args = [*args,'-o',image]
	subprocess.run(args,check=True)
	code, used, free = inspect(image,secure,vault)
	name = 'secure' if secure else 'ordinary'
	print(f'RP2350 layout {name} text={code} static_span={used} gap={free}')
	for extra in (0,1):
		fill = directory/'fill.o'
		subprocess.run(['arm-none-eabi-as','-mcpu=cortex-m33','-o',fill],check=True,text=True,
			input=f'.section .bss.reserve,"aw",%nobits\n.global reserve\nreserve: .space {free+extra}\n')
		probe = [*args[:-2], '-Wl,-u,reserve', fill, '-o', directory/'probe.elf']
		test = subprocess.run(probe,capture_output=True,text=True)
		if not extra:
			need(test.returncode==0 and inspect(directory/'probe.elf',secure,vault)[2]==0, test.stderr)
		else:
			need(test.returncode!=0 and 'stack collision' in test.stderr, 'failed to detect stack collision')


def build(mode, lib, directory):
	services = mode=='services'
	vault = mode in ('relay','concurrent','services')
	need(vault or mode=='credential', 'unknown suite')
	keys = ROOT/'tests/arm_vault_tls/config.h' if vault else lib/'source/pico-keys-sdk/config/mbedtls_config.h'
	includes = Path(os.environ['MBEDTLS_DIR']) if vault else lib/'source/pico-keys-sdk/third-party/mbedtls'
	gates = ['tls'] if vault else ['assertion','credential']
	target = TARGET
	if services:
		keys = ROOT/'tests/arm_services/config.h'
		gates += ['assertion','credential']
		target = [opt for opt in TARGET if not opt.startswith(('-mfloat-abi=', '-mfpu='))] + ['-mfloat-abi=soft']
	options = [*target, '-mcmse','-DPICO_RP2350=1',f'-DMBEDTLS_CONFIG_FILE="{keys}"',
		'-I'+str(includes/'include'), '-I'+str(includes), '-I'+str(ROOT/'keycore/include')]
	# Windowを使う側にも同じコア検査を適用し、AN505用のinline定義と混ぜない。
	if services:
		options.append('-DKEYCORE_CMSE_SERVICES=1')
	if mode in ('concurrent','services'):
		options.append('-DKEYCORE_VAULT_RELAY_ANCHORS=1')
	def compile_object(source, *flags):
		out = directory/(source.stem+'.o')
		subprocess.run([*options,*flags,'-c',source,'-o',out],check=True)
		return out
	objects = [compile_object(PLATFORM/f'cmse_{role}.cpp') for role in gates]
	if vault:
		objects.append(compile_object(ROOT/'tests/vault_relay/secure.cpp','-DKEYCORE_CMSE_VAULT=1'))
	if not vault or services:
		objects.append(compile_object(ROOT/'tests/arm_scp03/credential.cpp','-DNDEBUG',
			'-DKEYCORE_CMSE_ELEMENT=1','-isystem',Path(os.environ['TINYCBOR_DIR'])/'src'))
	api = directory/'secure-api.o'
	s = [*target,'-mcmse','-T',TEST/'secure.ld','-Wl,-u,test,--wrap=calloc,--wrap=free',
		'-Wl,--defsym=__keycore_tls_mailbox=0x20060800,--defsym=__keycore_ns_mailbox=0x20060000',
		f'-Wl,--section-start=.gnu.sgstubs=0x100fffe0,--cmse-implib,--out-implib={api}',
		'startup.o',*objects,'-Wl,--start-group']
	n = [*target,'-T',TEST/'ordinary.ld','ns.o',api]
	if services:
		s.extend(['protected.o','deps/libcbor.a','deps/scp03/libnxp_scp03.a','deps/nxp/libnxp_t1.a'])
		n.extend(['ns-fido.o','public.o'])
	if vault:
		s.extend(['-L'+str(lib),'-lmbedtls','-lmbedx509','-lmbedcrypto','-lm'])
		n.append('-lc')
	else:
		s.extend(['protected.o','parser.o','encoder.o','../scp03/libnxp_scp03.a','../nxp/libnxp_t1.a',
			lib/'output/libmbedtls.a'])
		n.append('public.o')
	s.extend(['-lc','-lgcc','-Wl,--end-group'])
	n.append('-lgcc')
	link(s, directory/'s.elf',True,vault,directory)
	exports = subprocess.check_output(['arm-none-eabi-nm','--defined-only',api],text=True).splitlines()
	expect = {'tls_step'} if vault else set()
	if not vault or services:
		expect.update({'assertion_begin','assertion_poll','credential_poll'})
	need(len(exports)==len(expect) and {line[11:] for line in exports}=={'keycore_'+k for k in expect} and
		all(re.fullmatch(r'100fff(e[08]|f[08]) A keycore_\w+', line) for line in exports), 'gateway exports')
	link(n, directory/'ns.elf',False,vault,directory)
	if services:
		subprocess.run([sys.executable,ROOT/'scripts/check_cmse_fp.py','--secure',
			directory/'s.elf',directory/'ns.elf'],check=True)


if __name__=='__main__':
	with tempfile.TemporaryDirectory() as work:
		build(sys.argv[1],Path(sys.argv[2]).resolve(),Path(work))

#!/bin/sh
set -eu
root=$(CDPATH= cd -- "$(dirname -- "$0")/.." && pwd)
cd "$root"
. scripts/upstream-lock.sh
. scripts/verify-upstream.sh
export PICO_SDK_PATH="$root/third_party/local/pico-sdk"
export CMAKE_PREFIX_PATH="$root/build/picotool-install:$root/build/pioasm-install"
export PATH="$root/build/picotool-install/bin:$root/build/pioasm-install/bin:$PATH"
export CMAKE_POLICY_VERSION_MINIMUM=3.5
for cmd in git cmake ninja python3 arm-none-eabi-g++ sha256sum; do
	command -v "$cmd" >/dev/null 2>&1 || { printf 'Missing tool: %s\n' "$cmd" >&2; exit 1; }
done
verify_upstream_checkout "$PICO_SDK_PATH" "$PICO_SDK_REV"
verify_upstream_checkout "$root/third_party/local/picotool" "$PICOTOOL_REV"
out="$root/build/pico-peripheral-evaluation"
cmake --fresh -S keycore/examples/pico-peripheral -B "$out" -G Ninja -DPICO_BOARD=pico -DPICO_PLATFORM=rp2040 -DCMAKE_BUILD_TYPE=Release
cmake --build "$out" --target pico_peripheral_baseline pico_peripheral_rtc
cd "$out"
for mode in baseline rtc; do
	name="pico_peripheral_$mode"
	python3 "$root/scripts/firmware-size.py" "$name.uf2" --profile split --output "$name-flash.json"
	python3 "$root/scripts/elf-size.py" "$name.elf" --output "$name-ram.json"
done
python3 - <<'PY'
import json
from pathlib import Path
for label, suffix, field in [('Flash span', 'flash', 'flash_span_bytes'), ('Static RAM sections', 'ram', 'ram_allocated_section_bytes')]:
	base, rtc = (json.loads(Path(f'pico_peripheral_{mode}-{suffix}.json').read_text())[field] for mode in ('baseline','rtc'))
	print(f'{label}: baseline={base} rtc={rtc} delta={rtc-base:+d} bytes')
PY
sha256sum pico_peripheral_baseline.uf2 pico_peripheral_rtc.uf2 > SHA256SUMS
sha256sum -c SHA256SUMS
git -C "$root" rev-parse HEAD > keycore-commit.txt
printf 'Evaluation only; no firmware flashing or hardware acceptance performed.\n'

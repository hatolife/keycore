#!/bin/sh
# 0127。RAM編集評価版。SSS44の左とFG16専用。0124の入力専用右と対にする。
set -eu
root=$(CDPATH= cd -- "$(dirname -- "$0")/.." && pwd)
[ "$#" = 0 ] || { printf 'Usage: sh scripts/build-sss44-ram.sh\n' >&2; exit 2; }
profile=sss44-ram
board=rp2350ss_fg16
mode=integrated
. "$root/scripts/rp2350-auth-build.sh"

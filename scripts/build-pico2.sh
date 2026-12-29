#!/bin/sh
# 0120。4 MiB Pico 2の試験専用。通常の配布・保存用構成に混ぜない。
set -eu
root=$(CDPATH= cd -- "$(dirname -- "$0")/.." && pwd)
case "${1:-}" in
	minimal|integrated) mode=$1 ;;
	*) printf 'Usage: sh scripts/build-pico2.sh minimal|integrated\n' >&2; exit 2 ;;
esac
[ "$#" = 1 ] || exit 2
profile=pico2
board=pico2
. "$root/scripts/rp2350-auth-build.sh"

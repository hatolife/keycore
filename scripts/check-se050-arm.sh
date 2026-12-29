#!/bin/sh
set -eu
if [ "$#" != 1 ]; then printf 'Usage: sh scripts/check-se050-arm.sh build/pico2-<mode>.<id>\n' >&2; exit 2; fi
exec sh "$(dirname -- "$0")/check-pico2-verifier.sh" "$1" se050

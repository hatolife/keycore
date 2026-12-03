#!/bin/sh
set -eu
root=$(CDPATH= cd -- "$(dirname -- "$0")/.." && pwd)
work=$(mktemp -d)
trap 'rm -rf "$work"' EXIT HUP INT TERM
for cxx in g++ clang++; do
	"$cxx" -std=c++14 -Wall -Wextra -Werror -fsanitize=address,undefined -fno-omit-frame-pointer -fno-pie -no-pie -pthread -I"$root/keycore/auth/entropy" "$root/tests/drbg_policy.cpp" -o "$work/test"
	"$work/test"
done

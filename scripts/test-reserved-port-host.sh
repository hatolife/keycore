#!/bin/sh
set -eu
root=$(CDPATH= cd -- "$(dirname -- "$0")/.." && pwd)
work=$(mktemp -d)
trap 'rm -rf "$work"' EXIT HUP INT TERM
# Linux x86-64でXIP/SRAMの固定アドレスを匿名メモリとして模擬する。
mkdir -p "$work/pico"
printf '%s\n' '#pragma once' 'inline unsigned get_core_num(){ return 0; }' > "$work/pico/multicore.h"
printf '%s\n' '#include <reserved_port.hpp>' '#include <staged_history_port.hpp>' 'void test(keycore::Rp2040FlashPort& p){ keycore::ReservedFlash<keycore::Rp2040FlashPort> f(p,512); f.run([](auto& b){ return b.erase(0); }); }' 'void history(keycore::StagedRp2040HistoryPort& p){ keycore::FlashLayout old{}, next{}; (void)p.layouts(old,next); }' 'void history48(keycore::StagedRp2040History48Port& p){ keycore::FlashLayout old{}, next{}; (void)p.layouts(old,next); }' > "$work/adapter.cpp"
for compiler in gcc clang; do
	case "$compiler" in gcc) cxx=g++ ;; clang) cxx=clang++ ;; esac
	"$compiler" -std=c11 -O2 -Wall -Wextra -Werror -fsanitize=address,undefined -fno-omit-frame-pointer -fno-pie -no-pie -I"$root/keycore/auth/flash" "$root/tests/reserved_port.c" -o "$work/test"
	"$work/test"
	"$compiler" -std=c11 -O2 -Wall -Wextra -Werror -fsanitize=address,undefined -fno-omit-frame-pointer -fno-pie -no-pie -I"$root/keycore/auth/flash" "$root/tests/history_reserved_port.c" -o "$work/history-test"
	"$work/history-test"
	"$compiler" -std=c11 -O2 -Wall -Wextra -Werror -fsanitize=address,undefined -fno-omit-frame-pointer -fno-pie -no-pie -DKEYCORE_HISTORY_RESERVED_48K=1 -I"$root/keycore/auth/flash" "$root/tests/history_reserved_port.c" -o "$work/history48-test"
	"$work/history48-test"
	for mode in start-timeout end-timeout; do
		status=0
		"$work/test" "$mode" || status=$?
		[ "$status" -eq 77 ] || exit 1
	done
	"$cxx" -std=c++14 -Wall -Wextra -Werror -I"$work" -I"$root/keycore/auth/flash" -I"$root/keycore/modules/storage_journal" -fsyntax-only "$work/adapter.cpp"
done

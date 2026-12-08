#!/bin/sh
set -eu
root=$(CDPATH= cd -- "$(dirname -- "$0")/.." && pwd)
cd "$root"
mode=${1:-all}
case "$mode" in
	-h|--help) printf 'Usage: sh scripts/check-initial-environment.sh [origin|wsl|all]\n'; exit 0 ;;
	origin|wsl|all) [ "$#" -le 1 ] || exit 2 ;;
	*) printf 'Invalid mode: %s\n' "$mode" >&2; exit 2 ;;
esac
mkdir -p build
out=$(mktemp -d "$root/build/initial-acceptance.XXXXXX")
revision=$(git rev-parse HEAD)
printf '%s\n' "$revision" > "$out/keycore-commit.txt"
git status --porcelain > "$out/keycore-worktree-status.txt"
uname -srm > "$out/environment.txt"
printf 'case\tstatus\texit_code\n' > "$out/results.tsv"
failed=0
record(){
	printf '%s\t%s\t%s\n' "$1" "$2" "$3" >> "$out/results.tsv"
	printf '%s: %s (%s)\n' "$1" "$2" "$3"
	if [ "$2" != PASS ]; then failed=1; fi
}
run_case(){
	name=$1
	shift
	printf '\n== %s ==\nLog: %s/%s.log\n' "$name" "$out" "$name"
	# teeの終了コードと対象コマンドの終了コードを独立して確認する。
	if (if "$@"; then printf '0\n' > "$out/$name.exit"; else printf '%s\n' "$?" > "$out/$name.exit"; fi) 2>&1 | tee "$out/$name.log"; then
		code=$(cat "$out/$name.exit") || code=1
		case "$code" in ''|*[!0-9]*) code=1 ;; esac
	else
		code=1
	fi
	if [ "$code" = 0 ]; then record "$name" PASS 0; return 0; fi
	record "$name" FAIL "$code"
	return 1
}
origin_check(){
	cmake -S . -B build/initial-origin -G Ninja -DBUILD_TESTING=ON || return $?
	cmake --build build/initial-origin --target keycore_manager_http_ui_tests || return $?
	python3 tests/test_manager_http_ui.py build/initial-origin/keycore_manager_http_ui_tests --case origin
}
wsl_check(){
	flavor=$1
	expected=$2
	latest="$root/build/uf2/latest"
	previous=$(readlink "$latest" 2>/dev/null || :)
	sh scripts/build-wsl.sh "$flavor" || return $?
	[ -L "$latest" ] && [ -f "$latest/SHA256SUMS" ] && [ -f "$latest/keycore-commit.txt" ] || return 1
	[ "$(readlink "$latest")" != "$previous" ] || return 1
	[ "$(cat "$latest/keycore-commit.txt")" = "$revision" ] || return 1
	set -- "$latest"/*.uf2
	[ "$#" = "$expected" ] || return 1
	for uf2 in "$@"; do [ -s "$uf2" ] || return 1; done
	(cd "$latest" && sha256sum -c SHA256SUMS) > "$out/$flavor-check.log" || return $?
	(cd "$latest" && sha256sum ./*.uf2) > "$out/$flavor-recomputed-SHA256SUMS" || return $?
	cmp -s "$latest/SHA256SUMS" "$out/$flavor-recomputed-SHA256SUMS" || return 1
	cp "$latest/SHA256SUMS" "$out/$flavor-SHA256SUMS" || return $?
	cp "$latest/source-paths.tsv" "$out/$flavor-source-paths.tsv" || return $?
	readlink "$latest" > "$out/$flavor-output.txt"
}
printf 'Revision: %s\nResults: %s\n' "$revision" "$out"
if [ "$mode" = origin ] || [ "$mode" = all ]; then
	run_case manager-origin origin_check || :
fi
if [ "$mode" = wsl ] || [ "$mode" = all ]; then
	# Linuxでの成功を実WSLの受入成功と混同しない。
	if grep -qi microsoft /proc/sys/kernel/osrelease; then
		if run_case wsl-basic wsl_check basic 5; then
			run_case wsl-all wsl_check all 13 || :
		else
			record wsl-all BLOCKED 1
		fi
	else
		record wsl-basic BLOCKED 1
		record wsl-all BLOCKED 1
	fi
fi
printf '\nResults: %s/results.tsv\n' "$out"
cat "$out/results.tsv"
exit "$failed"

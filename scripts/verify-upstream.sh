# 固定コミット・追跡済みファイル・再帰サブモジュールを検証する。
verify_upstream_checkout(){
	[ "$(git -C "$1" rev-parse HEAD)" = "$2" ] || { printf 'Unexpected revision: %s\n' "$1" >&2; return 1; }
	changes=$(git -C "$1" status --porcelain --untracked-files=no --ignore-submodules=untracked) || return 1
	[ -z "$changes" ] || { printf 'Modified checkout: %s\n' "$1" >&2; return 1; }
	modules=$(git -C "$1" submodule status --recursive) || return 1
	if printf '%s\n' "$modules" | grep -q '^[+U-]'; then
		printf 'Unverified submodule: %s\n%s\n' "$1" "$modules" >&2
		return 1
	fi
}

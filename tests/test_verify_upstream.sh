#!/bin/sh
set -eu
root=$(CDPATH= cd -- "$(dirname -- "$0")/.." && pwd)
. "$root/scripts/verify-upstream.sh"
work=$(mktemp -d)
trap 'rm -rf "$work"' EXIT HUP INT TERM
export GIT_AUTHOR_NAME=Test GIT_AUTHOR_EMAIL=test@example.invalid GIT_COMMITTER_NAME=Test GIT_COMMITTER_EMAIL=test@example.invalid
for repo in child parent; do
	git init -q "$work/$repo"
	printf '%s\n' "$repo" > "$work/$repo/file"
	git -C "$work/$repo" add file
	git -C "$work/$repo" commit -qm initial
done
git -C "$work/parent" -c protocol.file.allow=always submodule add -q "$work/child" sub
git -C "$work/parent" commit -qm submodule
rev=$(git -C "$work/parent" rev-parse HEAD)
verify_upstream_checkout "$work/parent" "$rev"
reject(){
	if verify_upstream_checkout "$@"; then printf 'Unexpected acceptance\n' >&2; exit 1; fi
}
reject "$work/parent" 0000000000000000000000000000000000000000
printf 'changed\n' >> "$work/parent/file"
reject "$work/parent" "$rev"
git -C "$work/parent" restore file
printf 'changed\n' >> "$work/parent/sub/file"
reject "$work/parent" "$rev"
git -C "$work/parent/sub" restore file
printf 'untracked\n' > "$work/parent/sub/marker"
verify_upstream_checkout "$work/parent" "$rev"
rm "$work/parent/sub/marker"
subrev=$(git -C "$work/parent/sub" rev-parse HEAD)
git -C "$work/parent/sub" commit --allow-empty -qm mismatch
reject "$work/parent" "$rev"
git -C "$work/parent/sub" checkout -q --detach "$subrev"
git -C "$work/parent" submodule deinit -f -- sub >/dev/null
reject "$work/parent" "$rev"
git -C "$work/parent" -c protocol.file.allow=always submodule update --init --recursive >/dev/null
verify_upstream_checkout "$work/parent" "$rev"
printf 'PASS: upstream checkout verification\n'

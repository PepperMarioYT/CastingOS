#!/usr/bin/env bash
set -euo pipefail
asset="${1:?asset filename}"
case "$asset" in KVMCast-windows-x64.zip|KVMCast-macos-universal.zip|KVMCast-linux-x86_64.tar.gz) ;; *) exit 2;; esac
[[ "$GITHUB_REPOSITORY" == PepperMarioYT/CastingOS && "$GITHUB_REF" == refs/heads/main && "$(git rev-parse HEAD)" == "$GITHUB_SHA" ]]
release_sha="${CASTING_OS_RELEASE_SHA:-$GITHUB_SHA}"
[[ "$release_sha" == "$GITHUB_SHA" || "$release_sha" == 3dd48dbba8b4a9b052cb341eb9674759883c952b ]]
test -s "$asset"
tag=v0.7-beta3
work="$(mktemp -d)"
trap 'rm -rf "$work"' EXIT
gh release view "$tag" --repo "$GITHUB_REPOSITORY" --json isDraft,isPrerelease,tagName,targetCommitish,assets > "$work/meta"
# Use Python instead of relying on jq being installed on every OS.
py=python3
if [[ "${RUNNER_OS:-}" == Windows ]]; then py=python; fi
"$py" - "$work/meta" "$tag" "$release_sha" <<'PY'
import json,sys
m=json.load(open(sys.argv[1]))
assert m['isDraft'] and m['isPrerelease'] and m['tagName']==sys.argv[2] and m['targetCommitish']==sys.argv[3]
PY
if "$py" - "$work/meta" "$asset" <<'PY'
import json,sys
sys.exit(0 if any(a["name"]==sys.argv[2] for a in json.load(open(sys.argv[1]))["assets"]) else 1)
PY
then
    echo "Asset already attached; checking exact bytes."
else
    gh release upload "$tag" "$asset" --repo "$GITHUB_REPOSITORY"
fi
gh release download "$tag" --repo "$GITHUB_REPOSITORY" --pattern "$asset" --dir "$work"
cmp "$asset" "$work/$asset"

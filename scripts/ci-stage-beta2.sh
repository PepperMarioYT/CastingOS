#!/usr/bin/env bash
# Sequence 2 only. Previous draft is read-only. Signing and uploading are
# separate steps; neither step activates the catalog or publishes a release.
set -euo pipefail
umask 077
export LC_ALL=C
cd "$(dirname "$0")/.."
mode="${1:?fetch, sign or upload}"
stage="$(realpath "${2:?stage path}")"
previous="$(realpath "${3:?previous path}")"
tag=v0.7-beta2
prev_tag=v0.7-beta1
repo=PepperMarioYT/CastingOS
prev_id=490260195
prev_commit=2b18ba4d758ea4b0e09b6721a5fc1d366b7e169e
prev_boot_sha=0d6c2acaebc0efbd0eb2db4910f01f0f93a346a6cfcb23ba4979cc6623146dca
edge=CastingOS-0.7-beta1-to-0.7-beta2.update.zip
[[ "${GITHUB_REPOSITORY:?}" == "$repo" && "${GITHUB_REF:?}" == refs/heads/main ]]
[[ "${GITHUB_SHA:?}" =~ ^[0-9a-f]{40}$ ]]
test "$(git rev-parse HEAD)" = "$GITHUB_SHA"
payloads=(CastingOS-0.7-beta2-x86_64.iso CastingOS-boot-payload.zip BUILD-INPUTS.txt BUILD-TESTS.txt)
assets=("${payloads[@]}" "$edge" SHA256SUMS SHA256SUMS.sig catalog.txt catalog.txt.sig)
work="$(mktemp -d)"
trap 'rm -rf "$work"' EXIT
signers="$work/allowed_signers"
awk 'NR==1 && $1=="ssh-ed25519" && NF>=2{print "casting-os-release "$1" "$2}' updates/release.pub > "$signers"
test -s "$signers"
ssh-keygen -l -f updates/release.pub
export UPDATE_SIGNERS="$signers"
. rootfs/update-engine
verify_checksums(){
    local dir="$1";shift
    (cd "$dir"; awk '{print $2}' SHA256SUMS | diff - <(printf '%s\n' "$@"); sha256sum -c SHA256SUMS)
}
verify_previous(){
    (cd "$previous"
      printf '%s  CastingOS-boot-payload.zip\n' "$prev_boot_sha" | sha256sum -c -
      ssh-keygen -Y verify -f "$signers" -I casting-os-release -n casting-os-release-assets -s SHA256SUMS.sig < SHA256SUMS
      grep -Fx "$prev_boot_sha  CastingOS-boot-payload.zip" SHA256SUMS
      printf 'CASTING-CATALOG 1\n' | cmp - catalog.txt
      ssh-keygen -Y verify -f "$signers" -I casting-os-release -n casting-os-update -s catalog.txt.sig < catalog.txt)
}
verify_signed(){
    local dir="$1"
    verify_checksums "$dir" "${payloads[@]}" "$edge"
    ssh-keygen -Y verify -f "$signers" -I casting-os-release -n casting-os-update -s "$dir/catalog.txt.sig" < "$dir/catalog.txt"
    ssh-keygen -Y verify -f "$signers" -I casting-os-release -n casting-os-release-assets -s "$dir/SHA256SUMS.sig" < "$dir/SHA256SUMS"
    update_catalog_plan "$dir/catalog.txt" 1 0.7-beta1 "$work/plan"
    printf '1 2 0.7-beta1 0.7-beta2 %s %s %s\n' "$edge" "$(stat -c %s "$dir/$edge")" "$(update_hash "$dir/$edge")" | cmp - "$work/plan"
    update_catalog_plan "$dir/catalog.txt" 2 0.7-beta2 "$work/latest"
    test ! -s "$work/latest"
}
verify_transition(){
    # Reconstruct new boot files from exact old payload and signed package
    # using the production update engine; don't run either image.
    local dir="$1"
    rm -rf "$work/old" "$work/new" "$work/reconstructed"
    python3 - "$previous/CastingOS-boot-payload.zip" "$dir/CastingOS-boot-payload.zip" "$work" <<'PY'
import sys
from pathlib import Path
sys.path.insert(0, "scripts")
from release_sign import unpack
assert unpack(Path(sys.argv[1]),Path(sys.argv[3])/"old")== (1,"0.7-beta1")
assert unpack(Path(sys.argv[2]),Path(sys.argv[3])/"new")== (2,"0.7-beta2")
PY
    # update_prepare uses positional shell variables internally; isolate it
    # so its globals cannot change the stage path or signing work directory.
    (update_prepare "$dir/$edge" "$work/old" "$work/reconstructed" 1 2 0.7-beta1 0.7-beta2)
    diff -qr "$work/new" "$work/reconstructed"
    printf 'Exact reconstructed Beta 2 boot payload verified.\n'
}
case "$mode" in
fetch)
    test -n "${GH_TOKEN:-}"
    # Fixed previous release ID, tag, exact reviewed commit and boot digest.
    gh api "repos/$repo/releases/$prev_id" > "$work/previous.json"
    jq -e --arg tag "$prev_tag" --arg sha "$prev_commit" '.tag_name==$tag and .target_commitish==$sha and .prerelease==true' "$work/previous.json" >/dev/null
    for name in CastingOS-boot-payload.zip SHA256SUMS SHA256SUMS.sig catalog.txt catalog.txt.sig; do
        gh release download "$prev_tag" --repo "$repo" --pattern "$name" --dir "$previous"
    done
    verify_previous
    ;;
sign)
    verify_previous
    verify_checksums "$stage" "${payloads[@]}"
    test -n "${CASTING_OS_SIGNING_KEY:-}"
    key="$work/release-key"
    printf '%s\n' "$CASTING_OS_SIGNING_KEY" > "$key"
    unset CASTING_OS_SIGNING_KEY
    chmod 600 "$key"
    timeout 180s python3 scripts/release_sign.py sign --tag "$tag" --new "$stage/CastingOS-boot-payload.zip" \
        --previous-tag "$prev_tag" --old "$previous/CastingOS-boot-payload.zip" --catalog "$previous/catalog.txt" \
        --key "$key" --pub updates/release.pub --out "$work/signed"
    cp "$work/signed/catalog.txt" "$work/signed/catalog.txt.sig" "$work/signed/$edge" "$stage/"
    # The build container runs as root, so its readable SHA256SUMS can be
    # root-owned even though the staging directory belongs to the runner.
    # Copy into a new runner-owned file, append there, then atomically replace
    # the directory entry. Never chmod the build files or relax permissions.
    manifest="$(mktemp "$stage/.SHA256SUMS.XXXXXX")"
    cat "$stage/SHA256SUMS" > "$manifest"
    (cd "$stage"; sha256sum "$edge") >> "$manifest"
    mv -f "$manifest" "$stage/SHA256SUMS"
    timeout 30s ssh-keygen -Y sign -f "$key" -n casting-os-release-assets "$stage/SHA256SUMS"
    rm -f "$key"
    verify_signed "$stage"
    verify_transition "$stage"
    ;;
upload)
    test -n "${GH_TOKEN:-}"
    verify_previous
    verify_signed "$stage"
    meta="$work/release.json"
    read_release(){
        gh release view "$tag" --repo "$repo" --json isDraft,isPrerelease,tagName,targetCommitish,assets,url > "$meta"
    }
    guard_draft(){
        jq -e --arg tag "$tag" --arg sha "$GITHUB_SHA" '.isDraft==true and .isPrerelease==true and .tagName==$tag and .targetCommitish==$sha' "$meta" >/dev/null
    }
    if ! read_release; then
        cat > "$work/notes.md" <<NOTES
## Casting OS 0.7 Beta 2 — unpublished candidate

- F3 live Miracast connection diagnostics and local report export.
- Expanded fixed monochrome status bar.
- Default-on standby automatic update installation, a cancellable warning, and a persistent failure hold.

Built from commit $GITHUB_SHA. The signed sequence 1 -> 2 update ZIP uses the exact verified Beta 1 boot payload. The catalog and checksums, ISO, boot payload, and build/test records are attached.

**Draft only:** physical Miracast, power-loss/upgrade hardware testing and licensing review are outstanding. Do not publish or activate the catalog before both releases and corresponding source have been reviewed.
NOTES
        gh release create "$tag" --repo "$repo" --target "$GITHUB_SHA" --title "Casting OS 0.7 Beta 2" --draft --prerelease --notes-file "$work/notes.md"
        read_release
    fi
    guard_draft
    mkdir "$work/existing" "$work/downloaded"
    for name in "${assets[@]}"; do
        if jq -e --arg name "$name" '.assets | any(.name == $name)' "$meta" >/dev/null; then
            gh release download "$tag" --repo "$repo" --pattern "$name" --dir "$work/existing"
            cmp "$stage/$name" "$work/existing/$name"
        else
            read_release;guard_draft
            gh release upload "$tag" "$stage/$name" --repo "$repo"
        fi
    done
    read_release;guard_draft
    for name in "${assets[@]}"; do
        gh release download "$tag" --repo "$repo" --pattern "$name" --dir "$work/downloaded"
        cmp "$stage/$name" "$work/downloaded/$name"
    done
    verify_signed "$work/downloaded"
    verify_transition "$work/downloaded"
    read_release;guard_draft
    url="$(jq -r .url "$meta")"
    printf 'Verified private draft: %s\n' "$url"
    if [[ -n "${GITHUB_STEP_SUMMARY:-}" ]]; then
        printf '## Beta 2 draft verified\n\n[Draft prerelease](%s) — still a draft. Exact Beta 1 → Beta 2 update reconstruction and downloaded signatures verified. No catalog activation.\n' "$url" >> "$GITHUB_STEP_SUMMARY"
    fi
    ;;
*) echo 'Expected fetch, sign or upload' >&2;exit 2;;
esac

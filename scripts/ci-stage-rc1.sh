#!/usr/bin/env bash
# Sequence 9 only. Previous public release is read-only. Signing and uploading are
# separate steps; neither step activates the catalog or publishes a release.
set -euo pipefail
umask 077
export LC_ALL=C
cd "$(dirname "$0")/.."
source_root="$PWD"
mode="${1:?fetch, sign or upload}"
stage="$(realpath "${2:?stage path}")"
previous="$(realpath "${3:?previous path}")"
tag=v0.7-rc1
prev_tag=v0.7-beta8
repo=PepperMarioYT/CastingOS
prev_id=490558761
prev_commit=8e07b903f203bc3a8c513b215cc582a7dd11a5ba
prev_boot_sha=0949754a1f3ed8afaf1ebe95888b183da05213594f474b0e228fe6cf8bf6a657
edge=CastingOS-0.7-beta8-to-0.7-rc1.update.zip
[[ "${GITHUB_REPOSITORY:?}" == "$repo" && "${GITHUB_REF:?}" == refs/heads/main ]]
[[ "${GITHUB_SHA:?}" =~ ^[0-9a-f]{40}$ ]]
test "$(git rev-parse HEAD)" = "$GITHUB_SHA"
payloads=(CastingOS-0.7-rc1-x86_64.iso CastingOS-boot-payload.zip BUILD-INPUTS.txt BUILD-TESTS.txt)
assets=("${payloads[@]}" "$edge" SHA256SUMS SHA256SUMS.sig catalog.txt catalog.txt.sig warnings.txt warnings.txt.sig)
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
      cmp "$source_root/updates/catalog.txt" catalog.txt
      cmp "$source_root/updates/catalog.txt.sig" catalog.txt.sig
      ssh-keygen -Y verify -f "$signers" -I casting-os-release -n casting-os-update -s catalog.txt.sig < catalog.txt)
}
verify_signed(){
    local dir="$1"
    verify_checksums "$dir" "${payloads[@]}" "$edge"
    ssh-keygen -Y verify -f "$signers" -I casting-os-release -n casting-os-update -s "$dir/catalog.txt.sig" < "$dir/catalog.txt"
    ssh-keygen -Y verify -f "$signers" -I casting-os-release -n casting-os-release-assets -s "$dir/SHA256SUMS.sig" < "$dir/SHA256SUMS"
    head -n -1 "$dir/catalog.txt" | cmp - "$previous/catalog.txt"
    update_catalog_plan "$dir/catalog.txt" 8 0.7-beta8 "$work/plan"
    printf '8 9 0.7-beta8 0.7-rc1 %s %s %s\n' "$edge" "$(stat -c %s "$dir/$edge")" "$(update_hash "$dir/$edge")" | cmp - "$work/plan"
    update_catalog_plan "$dir/catalog.txt" 9 0.7-rc1 "$work/latest"
    test ! -s "$work/latest"
    update_catalog_plan "$dir/catalog.txt" 1 0.7-beta1 "$work/full-plan"
    update_warning_plan "$dir/catalog.txt" "$work/full-plan" "$dir/warnings.txt" "$work/review-plan"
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
assert unpack(Path(sys.argv[1]),Path(sys.argv[3])/"old")== (8,"0.7-beta8")
assert unpack(Path(sys.argv[2]),Path(sys.argv[3])/"new")== (9,"0.7-rc1")
PY
    # update_prepare uses positional shell variables internally; isolate it
    # so its globals cannot change the stage path or signing work directory.
    (update_prepare "$dir/$edge" "$work/old" "$work/reconstructed" 8 9 0.7-beta8 0.7-rc1)
    diff -qr "$work/new" "$work/reconstructed"
    printf 'Exact reconstructed RC1 boot payload verified.\n'
}
case "$mode" in
fetch)
    test -n "${GH_TOKEN:-}"
    # Fixed previous release ID, tag, exact reviewed commit and boot digest.
    gh api "repos/$repo/releases/$prev_id" > "$work/previous.json"
    jq -e --arg tag "$prev_tag" --arg sha "$prev_commit" '.tag_name==$tag and .target_commitish==$sha and .prerelease==true and .draft==false' "$work/previous.json" >/dev/null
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
    python3 scripts/make_warnings.py "$stage/catalog.txt" updates/warnings-source.txt "$stage/warnings.txt"
    timeout 30s ssh-keygen -Y sign -f "$key" -n casting-os-update "$stage/warnings.txt"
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
## Casting OS 0.7 RC1 — Release Candidate 1

- Includes the unpublished Beta 9 Ambient and personalization improvements. Ambient is the default standby style for new installations; previous explicit settings are preserved.
- Six built-in gradients plus black, quick wallpaper selection and download shortcuts, night dimming, optional network address and pixel shift.
- Catalog-bound signed release warnings pause automatic installs and require manual review before confirmation on RC1 and later.
- Persistent prerelease indicator and 30-day release-build expiry. Update Now opens the signed updater; networking and clock recovery remain available.

Built from commit $GITHUB_SHA. The signed sequence 8 -> 9 update ZIP uses the exact verified Beta 8 boot payload. The catalog and checksums, ISO, boot payload, and build/test records are attached.

Release candidate, not stable. Automatic checks and signing gate publication; real HP Pavilion and wireless display validation remain outstanding. Existing signed updates from published releases are preserved.
NOTES
        gh release create "$tag" --repo "$repo" --target "$GITHUB_SHA" --title "Casting OS 0.7 RC1 — Release Candidate 1" --draft --prerelease --notes-file "$work/notes.md"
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
        printf '## RC1 draft verified\n\n[Draft prerelease](%s) — still a draft. Exact Beta 8 → RC1 update reconstruction and downloaded signatures verified. No catalog activation.\n' "$url" >> "$GITHUB_STEP_SUMMARY"
    fi
    ;;
*) echo 'Expected fetch, sign or upload' >&2;exit 2;;
esac

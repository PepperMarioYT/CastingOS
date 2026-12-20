#!/usr/bin/env bash
# Sequence 7 only. Previous public release is read-only. Signing and uploading are
# separate steps; neither step activates the catalog or publishes a release.
set -euo pipefail
umask 077
export LC_ALL=C
cd "$(dirname "$0")/.."
source_root="$PWD"
mode="${1:?fetch, sign or upload}"
stage="$(realpath "${2:?stage path}")"
previous="$(realpath "${3:?previous path}")"
tag=v0.7-beta7
prev_tag=v0.7-beta6
repo=PepperMarioYT/CastingOS
prev_id=490459613
prev_commit=b0d33aef38dca35a1a66081d5d1f29733e680c08
prev_boot_sha=c8577e811e4204937fd145639f7faf239714d18f58594e45a8b9efb80b0b7043
edge=CastingOS-0.7-beta6-to-0.7-beta7.update.zip
[[ "${GITHUB_REPOSITORY:?}" == "$repo" && "${GITHUB_REF:?}" == refs/heads/main ]]
[[ "${GITHUB_SHA:?}" =~ ^[0-9a-f]{40}$ ]]
test "$(git rev-parse HEAD)" = "$GITHUB_SHA"
payloads=(CastingOS-0.7-beta7-x86_64.iso CastingOS-boot-payload.zip BUILD-INPUTS.txt BUILD-TESTS.txt)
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
    update_catalog_plan "$dir/catalog.txt" 6 0.7-beta6 "$work/plan"
    printf '6 7 0.7-beta6 0.7-beta7 %s %s %s\n' "$edge" "$(stat -c %s "$dir/$edge")" "$(update_hash "$dir/$edge")" | cmp - "$work/plan"
    update_catalog_plan "$dir/catalog.txt" 7 0.7-beta7 "$work/latest"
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
assert unpack(Path(sys.argv[1]),Path(sys.argv[3])/"old")== (6,"0.7-beta6")
assert unpack(Path(sys.argv[2]),Path(sys.argv[3])/"new")== (7,"0.7-beta7")
PY
    # update_prepare uses positional shell variables internally; isolate it
    # so its globals cannot change the stage path or signing work directory.
    (update_prepare "$dir/$edge" "$work/old" "$work/reconstructed" 6 7 0.7-beta6 0.7-beta7)
    diff -qr "$work/new" "$work/reconstructed"
    printf 'Exact reconstructed Beta 7 boot payload verified.\n'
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
## Casting OS 0.7 Beta 7 — The Files Update

- Share and play new image, audio and video formats.
- Download Nature, Space and Art wallpaper libraries during setup or from Personalization.
- Wallpapers are fitted to the screen ratio; source credits are retained. GIFs are still images, and video playback depends on codec support.

Built from commit $GITHUB_SHA. The signed sequence 6 -> 7 update ZIP uses the exact verified Beta 6 boot payload. The catalog and checksums, ISO, boot payload, and build/test records are attached.

Prerelease. Publication and catalog activation occur after OS and native sender builds, signing and validation succeed. Owner has cleared hardware and licensing review; automated checks do not substitute for real-device testing.
NOTES
        gh release create "$tag" --repo "$repo" --target "$GITHUB_SHA" --title "Casting OS 0.7 Beta 7 — The Files Update" --draft --prerelease --notes-file "$work/notes.md"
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
        printf '## Beta 7 draft verified\n\n[Draft prerelease](%s) — still a draft. Exact Beta 6 → Beta 7 update reconstruction and downloaded signatures verified. No catalog activation.\n' "$url" >> "$GITHUB_STEP_SUMMARY"
    fi
    ;;
*) echo 'Expected fetch, sign or upload' >&2;exit 2;;
esac

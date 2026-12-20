#!/usr/bin/env bash
# Only stage a draft release. The build runs in a separate, exited container.
# The sign mode is the sole step receiving the release signing secret.
set -euo pipefail
umask 077
export LC_ALL=C
cd "$(dirname "$0")/.."
mode="${1:?sign or upload}"
stage="$(realpath "${2:?stage path}")"
tag=v0.7-beta1
repo=PepperMarioYT/CastingOS
[[ "${GITHUB_REPOSITORY:?}" == "$repo" && "${GITHUB_REF:?}" == refs/heads/main ]]
[[ "${GITHUB_SHA:?}" =~ ^[0-9a-f]{40}$ ]]
test "$(git rev-parse HEAD)" = "$GITHUB_SHA"
payloads=(CastingOS-0.7-beta1-x86_64.iso CastingOS-boot-payload.zip BUILD-INPUTS.txt BUILD-TESTS.txt)
assets=("${payloads[@]}" SHA256SUMS SHA256SUMS.sig catalog.txt catalog.txt.sig)
work="$(mktemp -d)"
trap 'rm -rf "$work"' EXIT
# Only the predetermined names are permitted in the checksum manifest.
verify_checksums() {
    local dir="$1"
    (cd "$dir"; awk '{print $2}' SHA256SUMS | diff - <(printf '%s\n' "${payloads[@]}"); sha256sum -c SHA256SUMS)
}
signers="$work/allowed_signers"
awk 'NR==1 && $1=="ssh-ed25519" && NF>=2{print "casting-os-release "$1" "$2}' updates/release.pub > "$signers"
test -s "$signers"
ssh-keygen -l -f updates/release.pub
verify_signed() {
    local dir="$1"
    verify_checksums "$dir"
    printf 'CASTING-CATALOG 1\n' | cmp - "$dir/catalog.txt"
    ssh-keygen -Y verify -f "$signers" -I casting-os-release -n casting-os-update -s "$dir/catalog.txt.sig" < "$dir/catalog.txt"
    ssh-keygen -Y verify -f "$signers" -I casting-os-release -n casting-os-release-assets -s "$dir/SHA256SUMS.sig" < "$dir/SHA256SUMS"
}
case "$mode" in
sign)
    verify_checksums "$stage"
    test -n "${CASTING_OS_SIGNING_KEY:-}"
    key="$work/release-key"
    printf '%s\n' "$CASTING_OS_SIGNING_KEY" > "$key"
    unset CASTING_OS_SIGNING_KEY
    chmod 600 "$key"
    # Validate that the secret matches the pinned public key before signing.
    timeout 60s python3 scripts/release_sign.py sign --tag "$tag"         --new "$stage/CastingOS-boot-payload.zip" --key "$key"         --pub updates/release.pub --out "$work/signed"
    cp "$work/signed/catalog.txt" "$work/signed/catalog.txt.sig" "$stage/"
    timeout 30s ssh-keygen -Y sign -f "$key" -n casting-os-release-assets "$stage/SHA256SUMS"
    rm -f "$key"
    verify_signed "$stage"
    echo 'Initial catalog and candidate asset checksum signatures verified against the pinned key.'
    ;;
upload)
    # GitHub token is provided only to this step. The secret is never needed
    # to upload, and the catalog is never committed to updates/ on main.
    test -n "${GH_TOKEN:-}"
    verify_signed "$stage"
    meta="$work/release.json"
    read_release() {
        gh release view "$tag" --repo "$repo" --json isDraft,isPrerelease,tagName,targetCommitish,assets,url > "$meta"
    }
    guard_draft() {
        jq -e --arg tag "$tag" --arg sha "$GITHUB_SHA"             '.isDraft == true and .isPrerelease == true and .tagName == $tag and .targetCommitish == $sha' "$meta" >/dev/null
    }
    if ! read_release; then
        cat > "$work/notes.md" <<EOF
## Casting OS 0.7 Beta 1 — unpublished candidate

Built from commit `$GITHUB_SHA`. The signed initial update catalog, exact boot payload, ISO, checksums and CI input/test records are attached.

The host test suite and disposable BIOS/UEFI installation checks passed for this rebuilt candidate. Physical hardware testing and licensing/corresponding-source review are outstanding.

**Do not publish this draft or activate the catalog until those checks are complete.** The catalog covers sequence 1; future releases must use this exact boot payload as their base.
EOF
        gh release create "$tag" --repo "$repo" --target "$GITHUB_SHA"           --title "Casting OS 0.7 Beta 1" --draft --prerelease --notes-file "$work/notes.md"
        read_release
    fi
    guard_draft
    # Never overwrite an existing asset. For a retry, re-use identical
    # attachments only; any mismatch stops the workflow for human review.
    mkdir "$work/existing" "$work/downloaded"
    for name in "${assets[@]}"; do
        if jq -e --arg name "$name" '.assets | any(.name == $name)' "$meta" >/dev/null; then
            gh release download "$tag" --repo "$repo" --pattern "$name" --dir "$work/existing"
            cmp "$stage/$name" "$work/existing/$name"
        else
            read_release; guard_draft
            gh release upload "$tag" "$stage/$name" --repo "$repo"
        fi
    done
    read_release; guard_draft
    # Verify the actual uploaded bytes and signature, not only the local copy.
    for name in "${assets[@]}"; do
        gh release download "$tag" --repo "$repo" --pattern "$name" --dir "$work/downloaded"
        cmp "$stage/$name" "$work/downloaded/$name"
    done
    verify_signed "$work/downloaded"
    read_release; guard_draft
    url="$(jq -r .url "$meta")"
    printf 'Verified private draft: %s\n' "$url"
    if [[ -n "${GITHUB_STEP_SUMMARY:-}" ]]; then
        {
            printf '## Casting OS Beta 1 draft staged\n\n'
            printf '[Draft prerelease](%s) — **still a draft**.\n\n' "$url"
            printf 'Rebuilt candidate checksums and signed catalog verified from downloaded draft assets.\n\n'
            printf 'Hardware and licensing review remain pending. The live catalog on main was not changed.\n'
        } >> "$GITHUB_STEP_SUMMARY"
    fi
    ;;
*) echo 'Expected sign or upload' >&2; exit 2;;
esac

#!/usr/bin/env bash
# Final release job only, after every OS and sender build succeeds.
# Signing key is used in the sign-native step, without the GitHub token.
set -euo pipefail
umask 077
export LC_ALL=C
cd "$(dirname "$0")/.."
mode="${1:?fetch, sign-native or publish}"
assets="$(realpath "${2:?asset directory}")"
repo=PepperMarioYT/CastingOS
tag=v0.7-beta3
edge=CastingOS-0.7-beta2-to-0.7-beta3.update.zip
[[ "$GITHUB_REPOSITORY" == "$repo" && "$GITHUB_REF" == refs/heads/main && "$GITHUB_SHA" =~ ^[0-9a-f]{40}$ ]]
test "$(git rev-parse HEAD)" = "$GITHUB_SHA"
release_sha="${CASTING_OS_RELEASE_SHA:-$GITHUB_SHA}"
[[ "$release_sha" == "$GITHUB_SHA" || "$release_sha" == 3dd48dbba8b4a9b052cb341eb9674759883c952b ]]
work="$(mktemp -d)"
trap 'rm -rf "$work"' EXIT
signers="$work/signers"
awk 'NR==1 && $1=="ssh-ed25519" && NF>=2{print "casting-os-release "$1" "$2}' updates/release.pub > "$signers"
test -s "$signers"
export UPDATE_SIGNERS="$signers"
. rootfs/update-engine
native=(KVMCast-windows-x64.zip KVMCast-macos-universal.zip KVMCast-linux-x86_64.tar.gz)
native_signed=("${native[@]}" NATIVE-BUILD-INPUTS.txt)
os=(CastingOS-0.7-beta3-x86_64.iso CastingOS-boot-payload.zip BUILD-INPUTS.txt BUILD-TESTS.txt "$edge")
required=("${os[@]}" SHA256SUMS SHA256SUMS.sig catalog.txt catalog.txt.sig "${native[@]}")
verify_sig(){
    ssh-keygen -Y verify -f "$signers" -I casting-os-release -n "$2" -s "$1.sig" < "$1"
}
checksums(){
    local manifest="$1";shift
    (cd "$assets"; awk '{print $2}' "$manifest" | diff - <(printf '%s\n' "$@");sha256sum -c "$manifest")
}
verify_os(){
    for f in "${required[@]}";do test -s "$assets/$f";done
    verify_sig "$assets/SHA256SUMS" casting-os-release-assets
    checksums SHA256SUMS "${os[@]}"
    verify_sig updates/catalog.txt casting-os-update
    verify_sig "$assets/catalog.txt" casting-os-update
    head -n -1 "$assets/catalog.txt" | cmp - updates/catalog.txt
    update_catalog_plan "$assets/catalog.txt" 2 0.7-beta2 "$work/plan"
    printf '2 3 0.7-beta2 0.7-beta3 %s %s %s\n' "$edge" "$(stat -c %s "$assets/$edge")" "$(update_hash "$assets/$edge")" | cmp - "$work/plan"
    update_catalog_plan "$assets/catalog.txt" 3 0.7-beta3 "$work/end"
    test ! -s "$work/end"
    if [[ "$release_sha" != "$GITHUB_SHA" ]];then
        # Resume only the exact previously validated OS bytes.
        (cd "$assets"; printf '%s\n' \
            'f3d11234428a01bad472eb1564b63737d28f82e1d3365035909f407fafce75b3  CastingOS-0.7-beta3-x86_64.iso' \
            '65973069e9f7d9ceb34ec9a988afbeaa94d840d866118377c3879c1821abadf4  CastingOS-boot-payload.zip' \
            '79c119c1d4e36938106b0521bf83c9c6206485d6f44f924ef9030d6403617420  CastingOS-0.7-beta2-to-0.7-beta3.update.zip' \
            '2ab846b2ba17f8a1e3518928930c5fa2493e441daeaf1a7feb7c256be5247b9e  catalog.txt' \
            'c2f4a5ea3a59a74e3ab4f575f1e43a82e2b708b0e196c5ff808b96802a974496  catalog.txt.sig' \
            '15bea6d699f28c83b8149cf093786e8e7d401dda463bcb91b5541ba6248b8e62  SHA256SUMS' \
            '153335c63178499a870f0d83ed75d059ff077592da4ba3689bc470393127694f  SHA256SUMS.sig' | sha256sum -c -)
    fi
}
release_meta(){
    gh release view "$tag" --repo "$repo" --json isDraft,isPrerelease,tagName,targetCommitish,assets,url > "$work/meta"
    jq -e --arg tag "$tag" --arg sha "$release_sha" '.tagName==$tag and .targetCommitish==$sha and .isPrerelease==true' "$work/meta" >/dev/null
}
check_tag(){
    git ls-remote origin "refs/tags/$tag" "refs/tags/$tag^{}" > "$work/tag"
    if [[ -s "$work/tag" ]];then
        # Allow annotated tag only if its peeled commit matches exactly.
        test "$(tail -n1 "$work/tag" | cut -f1)" = "$release_sha"
    fi
}
case "$mode" in
fetch)
    release_meta;check_tag
    for f in "${required[@]}";do gh release download "$tag" --repo "$repo" --pattern "$f" --dir "$assets";done
    verify_os
    ;;
sign-native)
    verify_os
    key="$work/key"
    printf '%s\n' "${CASTING_OS_SIGNING_KEY:?Missing key}" > "$key"
    unset CASTING_OS_SIGNING_KEY
    chmod 600 "$key"
    cmp <(ssh-keygen -y -f "$key" | cut -d' ' -f1-2) <(cut -d' ' -f1-2 updates/release.pub)
    printf 'Casting OS Beta 3 native sender build inputs\nOS source commit: %s\nNative sender source commit: %s\nNative sender source: https://github.com/%s/tree/%s\n' "$release_sha" "$GITHUB_SHA" "$repo" "$GITHUB_SHA" > "$assets/NATIVE-BUILD-INPUTS.txt"
    (cd "$assets";sha256sum "${native_signed[@]}" > NATIVE-SHA256SUMS)
    ssh-keygen -Y sign -f "$key" -n casting-os-release-assets "$assets/NATIVE-SHA256SUMS"
    rm -f "$key"
    verify_sig "$assets/NATIVE-SHA256SUMS" casting-os-release-assets
    checksums NATIVE-SHA256SUMS "${native_signed[@]}"
    ;;
publish)
    verify_os
    verify_sig "$assets/NATIVE-SHA256SUMS" casting-os-release-assets
    checksums NATIVE-SHA256SUMS "${native_signed[@]}"
    release_meta;check_tag
    mkdir "$work/verify"
    # For retries, reuse an existing valid signed native manifest. Ed25519
    # signatures need not have identical file bytes; signature and hashes must.
    for f in NATIVE-BUILD-INPUTS.txt NATIVE-SHA256SUMS NATIVE-SHA256SUMS.sig;do
        if ! jq -e --arg f "$f" '.assets|any(.name==$f)' "$work/meta" >/dev/null;then
            jq -e '.isDraft==true' "$work/meta" >/dev/null
            gh release upload "$tag" "$assets/$f" --repo "$repo"
        fi
        gh release download "$tag" --repo "$repo" --pattern "$f" --dir "$work/verify"
    done
    cmp "$work/verify/NATIVE-BUILD-INPUTS.txt" "$assets/NATIVE-BUILD-INPUTS.txt"
    cmp "$work/verify/NATIVE-SHA256SUMS" "$assets/NATIVE-SHA256SUMS"
    verify_sig "$work/verify/NATIVE-SHA256SUMS" casting-os-release-assets
    # Check catalog has not advanced or changed while the builds ran.
    git fetch origin main
    git show origin/main:updates/catalog.txt > "$work/current-catalog"
    git show origin/main:updates/catalog.txt.sig > "$work/current-signature"
    already_active=false
    if cmp -s "$work/current-catalog" "$assets/catalog.txt" && cmp -s "$work/current-signature" "$assets/catalog.txt.sig";then
        already_active=true
    else
        cmp "$work/current-catalog" updates/catalog.txt
        cmp "$work/current-signature" updates/catalog.txt.sig
    fi
    git show origin/main:updates/release.pub | cmp - updates/release.pub
    release_meta;check_tag
    if jq -e '.isDraft==true' "$work/meta" >/dev/null;then
        if [[ "$release_sha" != "$GITHUB_SHA" ]];then
            gh release view "$tag" --repo "$repo" --json body --jq .body > "$work/notes"
            if ! grep -Fq "$GITHUB_SHA" "$work/notes";then
                printf '\nNative sender build fixes: [source commit](https://github.com/%s/tree/%s). The signed OS image and update package remain from the original release commit. See signed NATIVE-BUILD-INPUTS.txt for both source commits.\n' "$repo" "$GITHUB_SHA" >> "$work/notes"
            fi
            gh release edit "$tag" --repo "$repo" --notes-file "$work/notes" --draft=false --prerelease=true
        else
            gh release edit "$tag" --repo "$repo" --draft=false --prerelease=true
        fi
    fi
    release_meta
    jq -e '.isDraft==false' "$work/meta" >/dev/null
    check_tag;test -s "$work/tag"
    # Verify every public asset, not merely the pre-publication draft.
    mkdir "$work/public"
    for f in "${required[@]}" NATIVE-BUILD-INPUTS.txt NATIVE-SHA256SUMS NATIVE-SHA256SUMS.sig;do
        gh release download "$tag" --repo "$repo" --pattern "$f" --dir "$work/public"
        if [[ "$f" == NATIVE-SHA256SUMS.sig ]];then
            verify_sig "$work/public/NATIVE-SHA256SUMS" casting-os-release-assets
        else
            cmp "$assets/$f" "$work/public/$f"
        fi
    done
    # Publish before making a device-visible catalog. The pair is one Git
    # commit, never a partial update, and push is non-force.
    if [[ "$already_active" != true ]];then
        git switch -C catalog-activation origin/main
        cp "$work/public/catalog.txt" updates/catalog.txt
        cp "$work/public/catalog.txt.sig" updates/catalog.txt.sig
        git add updates/catalog.txt updates/catalog.txt.sig
        git -c user.name='Casting OS release bot' -c user.email='41898282+github-actions[bot]@users.noreply.github.com' commit -m "Activate signed Casting OS 0.7 Beta 3 update catalog"
        gh auth setup-git
        git push origin HEAD:main
    fi
    printf '## Casting OS Beta 3 published\n\n[Release](%s) — signed update catalog activated on main.\n' "$(jq -r .url "$work/meta")" >> "$GITHUB_STEP_SUMMARY"
    ;;
*) exit 2;;
esac

#!/usr/bin/env bash
# CI build of the sequence-10 RC2 candidate. No signing key or GitHub token.
set -euo pipefail
export LC_ALL=C DEBIAN_FRONTEND=noninteractive
umask 022
cd /src
. /etc/os-release
[[ "$ID" == debian && "$VERSION_ID" == 13 && "$(dpkg --print-architecture)" == amd64 ]]
[[ "${CASTING_SOURCE_SHA:?}" =~ ^[0-9a-f]{40}$ ]]
[[ "${CASTING_IMAGE_REF:?}" =~ @sha256:[0-9a-f]{64}$ ]]
test -d /stage
test ! -e /stage/SHA256SUMS
KVER=7.3.4+deb13-amd64
COMMON=7.3.4+deb13
KPKGVER=7.3.4-1~bpo13+1
work="$(mktemp -d)"
trap 'rm -rf "$work"' EXIT
# Official signed Debian stable + backports. No arbitrary download URLs or
# disabled signature/validity checks. Kernel/header versions must match.
apt-get update
apt-get install -y --no-install-recommends ca-certificates
cat > /etc/apt/sources.list.d/casting-ci.list <<'EOF'
deb https://deb.debian.org/debian trixie non-free-firmware
deb https://deb.debian.org/debian trixie-backports main non-free-firmware
EOF
apt-get update
mapfile -t wifi_names < <(awk '/^Package: / {print $2}' WIFI-PACKAGES.txt)
mapfile -t installer_names < <(awk '/^Package: / {print $2}' INSTALLER-PACKAGES.txt)
runtime=()
firmware=()
for pkg in "${wifi_names[@]}"; do
    case "$pkg" in
        firmware-realtek) firmware+=("firmware-realtek/trixie-backports");;
        firmware-*) firmware+=("$pkg");;
        *) runtime+=("$pkg");;
    esac
done
test "${#runtime[@]}" -gt 0
test "${#firmware[@]}" -gt 0
test "${#installer_names[@]}" -gt 0
# Install runtime packages on the host first, then extract those SAME exact
# installed versions below. This avoids mixing different libc/OpenSSL ABIs.
# The approved draft is a freshly rebuilt candidate, not a claim that all
# currently available package versions equal the previous private candidate.
apt-get install -y --no-install-recommends     git build-essential gcc-14 zlib1g-dev python3 python3-pil     busybox-static kmod grub-pc-bin grub-efi-amd64-bin grub-common     xorriso mtools zstd tzdata libgdk-pixbuf-2.0-0 libwebp7 libopenh264-8     libasound2t64 libasound2-data ffmpeg libdrm-dev libgstreamer1.0-0     libgstreamer-plugins-base1.0-0 libgstreamer-plugins-bad1.0-0     gstreamer1.0-plugins-base gstreamer1.0-plugins-good     gstreamer1.0-plugins-bad gstreamer1.0-plugins-ugly openssh-server openssh-client libcrypt-dev     curl pahole bc unzip qemu-system-x86 qemu-system-data seabios ovmf     tesseract-ocr tesseract-ocr-eng     "${runtime[@]}" "${installer_names[@]}"     "linux-headers-$KVER=$KPKGVER" "linux-headers-$COMMON-common=$KPKGVER"     "linux-kbuild-$COMMON=$KPKGVER" "linux-base-$KVER=$KPKGVER"
test "$(git -c safe.directory=/src rev-parse HEAD)" = "$CASTING_SOURCE_SHA"
# Download via APT so Debian's signed package index supplies checksums.
# Record actual downloaded versions and package bytes for license review.
exact_installed() {
    local pkg version
    for pkg in "$@"; do
        version="$(dpkg-query -W -f='${Version}' "$pkg")"
        printf '%s=%s\n' "$pkg" "$version"
    done
}
mapfile -t runtime_exact < <(exact_installed "${runtime[@]}")
mapfile -t installer_exact < <(exact_installed "${installer_names[@]}")
mapfile -t kernel_exact < <(awk '/^Package: /{p=$2} /^Version: /{print p "=" $2}' KERNEL-PACKAGES.txt)
test "${#kernel_exact[@]}" -eq 4
[[ "${kernel_exact[*]}" == *"linux-modules-$KVER=$KPKGVER"* ]]
download_extract() {
    local kind="$1"; shift
    local dir="$work/$kind/debs" root="$work/$kind/root"
    mkdir -p "$dir" "$root"
    (cd "$dir"; apt-get download "$@")
    local deb
    for deb in "$dir"/*.deb; do
        dpkg-deb -x "$deb" "$root"
        printf '%s\t%s\t%s\t%s\n' "$kind"            "$(dpkg-deb -f "$deb" Package)" "$(dpkg-deb -f "$deb" Version)"            "$(sha256sum "$deb" | cut -d' ' -f1)" >> "$work/package-inputs"
    done
}
download_extract kernel "${kernel_exact[@]}"
download_extract wifi "${firmware[@]}" "${runtime_exact[@]}"
download_extract installer "${installer_exact[@]}"
kernel_root="$work/kernel/root"
kernel="$kernel_root/boot/vmlinuz-$KVER"
modules="$kernel_root/usr/lib/modules/$KVER"
if [[ ! -f "$kernel" ]]; then
    mkdir -p "$(dirname "$kernel")"
    cp "$modules/vmlinuz" "$kernel"
fi
test -f "$kernel"
test -d "$modules"
test -s updates/release.pub
ssh-keygen -l -f updates/release.pub
jobs="$(nproc)"; if ((jobs>4)); then jobs=4; fi
JOBS="$jobs" ./experimental-driver/build.sh
test -s experimental-driver/8821au.ko
# Full host regression suite. These tests never depend on the release secret.
make -j"$jobs" test-updates test-files test-wallpapers 2>&1 | tee "$work/host-tests.log"
g++ -std=c++17 -O2 -Wall -Wextra -Werror -pthread native/test_core.cpp -o "$work/native-core"
python3 native/test_core.py "$work/native-core" | tee -a "$work/host-tests.log"
python3 tests/test_rc2_release.py 2>&1 | tee -a "$work/host-tests.log"
out="$work/output"
# Official release-build timestamp, immutable inside the signed boot payload.
release_epoch="$(date -u +%s)"
python3 scripts/build.py --kernel "$kernel" --modules "$modules"   --busybox /usr/bin/busybox --wifi-root "$work/wifi/root"   --installer-root "$work/installer/root"   --experimental-driver experimental-driver/8821au.ko   --experimental-driver-source experimental-driver/8821au-corresponding-source.zip   --release-sequence 10 --release-name 0.7-rc2 --release-epoch "$release_epoch"   --update-public-key updates/release.pub --output "$out" 2>&1 | tee "$work/build.log"
# This work directory contains only public build inputs and output. Permit the
# unprivileged decoder to traverse it for the packaged-plugin regression.
chmod o+x "$work" "$out" "$out/rootfs"
GST_PLUGIN_SYSTEM_PATH_1_0="$out/rootfs/usr/lib/casting-gst" GST_PLUGIN_PATH_1_0="" GST_PLUGIN_SCANNER_1_0="$out/rootfs/bin/gst-plugin-scanner" make test-files 2>&1 | tee -a "$work/host-tests.log"
cmp <(cut -d' ' -f1-2 updates/release.pub) <(cut -d' ' -f2-3 "$out/rootfs/etc/casting-update-signers")
test -s "$out/rootfs/lib/modules/$KVER/extra/8821au.ko"
printf '10 0.7-rc2\n' | cmp - "$out/release"
# Test the exact image that will be staged. Only a new disposable VM disk
# is used, with software virtualization (no host storage or privileged VM).
python3 -u tests/test_install_vm.py   --qemu /usr/bin/qemu-system-x86_64 --qemu-data /usr/share/qemu   --iso "$out/CastingOS-0.7-rc2-x86_64.iso" --out "$work/vm-tests"   --ovmf-code /usr/share/OVMF/OVMF_CODE_4M.fd   --ovmf-vars /usr/share/OVMF/OVMF_VARS_4M.fd 2>&1 | tee "$work/vm-tests.log"
cp "$out/CastingOS-0.7-rc2-x86_64.iso" /stage/
python3 scripts/release_sign.py pack "$out" /stage/CastingOS-boot-payload.zip
{
    printf 'Casting OS RC2 CI candidate\nSource commit: %s\nBuild container: %s\n' "$CASTING_SOURCE_SHA" "$CASTING_IMAGE_REF"
    printf 'Prerelease timestamp: %s UTC\n' "$(date -u -d "@$release_epoch" +%Y-%m-%dT%H:%M:%S)"
    printf '\nExtracted packages (group, package, version, SHA-256):\n'
    sort "$work/package-inputs"
    printf '\nInstalled build/runtime packages (package, version, source, source version):\n'
    dpkg-query -W -f='${binary:Package}\t${Version}\t${source:Package}\t${source:Version}\n' | sort
    printf '\nExperimental driver source and module SHA-256:\n'
    sha256sum experimental-driver/8821au-corresponding-source.zip experimental-driver/8821au.ko
    printf '\nGenerated runtime dependency records:\n'
    cat MEDIA-DEPENDENCIES.txt WFD-DEPENDENCIES.txt DEBUG-DEPENDENCIES.txt
} > /stage/BUILD-INPUTS.txt
{
    printf 'Host regression suite:\n'; cat "$work/host-tests.log"
    printf '\nDisposable BIOS/UEFI installer test:\n'; cat "$work/vm-tests.log"
    printf '\nPhysical hardware and licensing clearance supplied by project owner; these automated tests are not physical hardware tests.\n'
} > /stage/BUILD-TESTS.txt
(cd /stage; sha256sum CastingOS-0.7-rc2-x86_64.iso CastingOS-boot-payload.zip BUILD-INPUTS.txt BUILD-TESTS.txt > SHA256SUMS; sha256sum -c SHA256SUMS)
chmod 644 /stage/*
printf 'Candidate built and tested. No assets or secrets sent to GitHub by the build container.\n'

#!/bin/sh
# Copyright (c) 2026 PepperMarioYT. SPDX-License-Identifier: MIT. See LICENSES/MIT.txt.
# Run on macOS with Xcode Command Line Tools. Builds a standalone ad-hoc-signed universal app.
set -eu
cd "$(dirname "$0")"
[ "$(uname -s)" = Darwin ] || { echo "Build this sender on macOS."; exit 1; }
mkdir -p "build/KVMCast.app/Contents/MacOS"
cp Info.plist "build/KVMCast.app/Contents/Info.plist"
for arch in arm64 x86_64; do
    xcrun swiftc -swift-version 5 -parse-as-library -O -target "$arch-apple-macosx13.0" KVMCastMac.swift -o "build/KVMCastMac-$arch"
done
xcrun lipo -create build/KVMCastMac-arm64 build/KVMCastMac-x86_64 -output "build/KVMCast.app/Contents/MacOS/KVMCastMac"
xcrun lipo -verify_arch arm64 x86_64 "build/KVMCast.app/Contents/MacOS/KVMCastMac"
codesign --force --sign - "build/KVMCast.app"
codesign --verify --deep --strict "build/KVMCast.app"
echo "Built build/KVMCast.app. Launch with: open build/KVMCast.app"

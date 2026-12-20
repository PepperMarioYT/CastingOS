#!/bin/sh
# Copyright (c) 2026 PepperMarioYT. SPDX-License-Identifier: MIT. See LICENSES/MIT.txt.
# Run on macOS with Xcode Command Line Tools. Builds a local unsigned-development app.
set -eu
cd "$(dirname "$0")"
[ "$(uname -s)" = Darwin ] || { echo "Build this sender on macOS."; exit 1; }
mkdir -p "build/KVMCast.app/Contents/MacOS"
cp Info.plist "build/KVMCast.app/Contents/Info.plist"
xcrun swiftc -swift-version 5 -parse-as-library -O -target "$(uname -m)-apple-macosx13.0" KVMCastMac.swift -o "build/KVMCast.app/Contents/MacOS/KVMCastMac"
codesign --force --sign - "build/KVMCast.app"
echo "Built build/KVMCast.app. Launch with: open build/KVMCast.app"

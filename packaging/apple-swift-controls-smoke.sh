#!/usr/bin/env bash
# Standalone source-only device SDK check. No game/title input, graphics,
# archive decoder, signing, app packaging, installation, or execution.
set -euo pipefail
umask 077
die() { printf 'Swift controls SDK smoke: %s\n' "$*" >&2; exit 1; }
[[ $# == 2 ]] || die 'usage: apple-swift-controls-smoke.sh SUPPORT_ROOT NEW_OUTPUT_DIR'
[[ "$(uname -s)" == Darwin ]] || die 'requires Apple macOS/Xcode iPhoneOS SDK'
support=$(cd "$1" && pwd -P)
out=$2
[[ ! -e "$out" && ! -L "$out" ]] || die 'choose fresh output directory'
mkdir -m 700 "$out"
out=$(cd "$out" && pwd -P)
sdk=$(xcrun --sdk iphoneos --show-sdk-path)
clang=$(xcrun --sdk iphoneos --find clang)
swift=$(xcrun --sdk iphoneos --find swiftc)
target=arm64-apple-ios15.0
source_c="$support/PadControls/Sources/PadInputState"
source_swift="$support/PadControls/Sources/PadControls"
native="$support/ControlsNative"
checker="$support/Runtime/cmake/check_ios_archive.py"

echo 'Swift controls SDK: compiling real PadInputState C reducer'
mkdir "$out/PadInputState"
cp "$source_c/include/PadInputState.h" "$out/PadInputState/"
printf 'module PadInputState { header "PadInputState.h" export * }\n' > "$out/PadInputState/module.modulemap"
"$clang" -target "$target" -isysroot "$sdk" -O2 -Werror=unguarded-availability-new \
  -std=c11 -I "$out/PadInputState" -c "$source_c/PadInputState.c" -o "$out/pad_input.o"

echo 'Swift controls SDK: compiling actual PadControls module'
"$swift" -target "$target" -sdk "$sdk" -swift-version 5 -I "$out/PadInputState" \
  -module-cache-path "$out/swift-cache" -emit-library -static -emit-module \
  -emit-module-path "$out/PadControls.swiftmodule" -module-name PadControls \
  "$source_swift"/*.swift -o "$out/libPadControls.a"
python3 -B "$checker" "$out/libPadControls.a" --deployment 15.0

echo 'Swift controls SDK: compiling actual native input coordinator + accessories'
"$swift" -target "$target" -sdk "$sdk" -swift-version 5 \
  -I "$out" -I "$out/PadInputState" \
  -Xcc -I"$native" -Xcc -I"$support/ControlsBridge" \
  -Xcc -I"$support/Runtime/PaintSplashIOS" -Xcc -I"$support/Timing/TitleMenuBridge" \
  -import-objc-header "$native/CSNativeInputBridging.h" -module-cache-path "$out/swift-cache" \
  -emit-library -static -emit-module -emit-module-path "$out/CSNativeInput.swiftmodule" \
  -emit-objc-header -emit-objc-header-path "$out/CSNativeInput-Swift.h" -module-name CSNativeInput \
  "$native/CSIOSInputCoordinator.swift" "$native/CSIOSAccessoryDriver.swift" -o "$out/libCSNativeInput.a"
python3 -B "$checker" "$out/libCSNativeInput.a" --deployment 15.0

echo 'Swift controls SDK: linking genuine PadControls device probe'
"$swift" -target "$target" -sdk "$sdk" -swift-version 5 \
  -I "$out" -I "$out/PadInputState" -module-cache-path "$out/swift-cache" \
  "$support/packaging/apple-smoke/PadControlsSmoke.swift" "$out/pad_input.o" \
  -Xlinker -force_load -Xlinker "$out/libPadControls.a" \
  -framework UIKit -framework Foundation -framework GameController \
  -o "$out/CSSwiftControlsLinkCheck"
xcrun --sdk iphoneos vtool -show-build "$out/CSSwiftControlsLinkCheck"
xcrun --sdk iphoneos otool -L "$out/CSSwiftControlsLinkCheck"
echo 'PASS: actual PadControls device link and native input Swift compile; native game link and device execution not checked.'

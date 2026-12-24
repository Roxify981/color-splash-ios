#!/usr/bin/env bash
# Device SDK compile/link validation of reviewed support source, no title input,
# no IPA/app bundle, no installation or signing, no uploads.
set -euo pipefail
umask 077
die() { printf 'SDK smoke: %s\n' "$*" >&2; exit 1; }
[[ $# == 7 ]] || die 'usage: apple-sdk-smoke.sh SUPPORT_ROOT PINNED_UPSTREAM_ROOT VULKAN_HEADERS_INCLUDE VOLK_ROOT VMA_INCLUDE SDL3_INCLUDE NEW_OUTPUT_DIR'
[[ "$(uname -s)" == Darwin ]] || die 'requires Apple macOS/Xcode iPhoneOS SDK'
support=$(cd "$1" && pwd -P)
upstream=$(cd "$2" && pwd -P)
vulkan=$(cd "$3" && pwd -P)
volk=$(cd "$4" && pwd -P)
vma=$(cd "$5" && pwd -P)
sdl=$(cd "$6" && pwd -P)
out=$7
[[ ! -e "$out" && ! -L "$out" ]] || die 'choose fresh output directory'
mkdir -m 700 "$out"
out=$(cd "$out" && pwd -P)
pin=c0ccf4b74c224f4e2957e64863a008fbdd6612cc
[[ "$(git -C "$upstream" rev-parse HEAD)" == "$pin" ]] || die 'upstream revision differs'
test -f "$upstream/runtime/src/input.h"
test -f "$vulkan/vulkan/vulkan.h"
test -f "$volk/volk.h"
test -f "$vma/vk_mem_alloc.h"
sdk=$(xcrun --sdk iphoneos --show-sdk-path)
clang=$(xcrun --sdk iphoneos --find clang)
cxx=$(xcrun --sdk iphoneos --find clang++)
swift=$(xcrun --sdk iphoneos --find swiftc)
ar=$(xcrun --sdk iphoneos --find ar)
target=arm64-apple-ios15.0
stage=${CS_SDK_SMOKE_STAGE:-all}
[[ "$stage" == all || "$stage" == native || "$stage" == mods ]] || die 'invalid SDK smoke stage'
common=(-target "$target" -isysroot "$sdk" -O2 -Werror=unguarded-availability-new)
includes=(-I"$support/Display" -I"$support/Pointer" -I"$support/Resolution"
    -I"$support/ControlsBridge" -I"$support/ControlsNative" -I"$support/PaintSplashDisplay/iOS" -I"$support/Timing" -I"$support/Timing/PaintSplashAdaptation"
    -I"$support/Timing/TitleMenuBridge" -I"$support/PaintSplashDisplay" -I"$support/Runtime/include"
    -I"$support/Runtime/Mods" -I"$support/Runtime/PaintSplashIOS" -I"$upstream/runtime/include" -I"$upstream/runtime/src"
    -I"$upstream/runtime/src/vk" -I"$vulkan" -I"$volk" -I"$vma" -I"$sdl" -DVK_USE_PLATFORM_METAL_EXT -DVK_NO_PROTOTYPES -DVMA_STATIC_VULKAN_FUNCTIONS=0 -DVMA_DYNAMIC_VULKAN_FUNCTIONS=1 -DVMA_VULKAN_VERSION=1001000)
frameworks=(-framework Foundation -framework UIKit -framework Metal -framework QuartzCore
    -framework CoreGraphics -framework GameController -framework AVFoundation -framework CoreHaptics)
device_objs=()
compile_c() {
    local src=$1 stem=$2
    "$clang" "${common[@]}" "${includes[@]}" -std=c11 -c "$support/$src" -o "$out/$stem.o"
    device_objs+=("$out/$stem.o")
}
compile_mm() {
    local src=$1 stem=$2
    "$cxx" "${common[@]}" "${includes[@]}" -std=c++17 -fobjc-arc -c "$support/$src" -o "$out/$stem.o"
    device_objs+=("$out/$stem.o")
}
compile_m() {
    local src=$1 stem=$2
    "$clang" "${common[@]}" "${includes[@]}" -fobjc-arc -c "$support/$src" -o "$out/$stem.o"
    device_objs+=("$out/$stem.o")
}
compile_cpp() {
    local src=$1 stem=$2
    "$cxx" "${common[@]}" "${includes[@]}" -std=c++17 -DPAINTSPLASH_IOS_NATIVE_INPUT=1 -c "$support/$src" -o "$out/$stem.o"
    device_objs+=("$out/$stem.o")
}
if [[ "$stage" == all || "$stage" == native ]]; then
compile_c Display/CSViewport.c viewport
compile_c Resolution/CSRenderScale.c render_scale
compile_c Pointer/CSPointerArbiter.c pointer
compile_m Display/CSGamePadMetalSurface.m metal_surface
compile_m ControlsBridge/CSGamePadTouchSurface.m touch_surface
compile_cpp ControlsBridge/CSPaintInput.cpp input
compile_cpp ControlsNative/CSIOSAccessories.cpp accessories
compile_mm Timing/CSDisplayDriver.mm display_clock
compile_mm Timing/PaintSplashAdaptation/CSPaintSplashDisplayClock.mm paintsplash_clock
# Header/object-only check calls real upstream interfaces without supplying stubs.
"$cxx" "${common[@]}" "${includes[@]}" -std=c++17 -c "$support/packaging/apple-smoke/TitleHeaderCheck.cpp"     -o "$out/title_bridge_compile_only.o"
# Real Vulkan/UIKit and input attachment source, compile-only here: the actual
# title renderer and HLE state must supply its symbols in the private full link.
"$cxx" "${common[@]}" "${includes[@]}" -std=c++17 -fobjc-arc -c "$support/PaintSplashDisplay/iOS/CSIOSNativeWindow.mm" -o "$out/native_window_compile_only.o"
"$cxx" "${common[@]}" "${includes[@]}" -std=c++20 -fobjc-arc -DCS_IOS_RENDER_TELEMETRY=1 -c "$support/PaintSplashDisplay/iOS/CSIOSGamePadView.mm" -o "$out/gamepad_view_compile_only.o"
"$cxx" "${common[@]}" "${includes[@]}" -std=c++17 -c "$support/ControlsNative/CSNativeInputBridge.cpp" -o "$out/native_input_compile_only.o"
"$cxx" "${common[@]}" "${includes[@]}" -std=c++20 -DPAINTSPLASH_IOS_NATIVE_INPUT=1 -c "$support/ControlsNative/CSControlsMailbox.cpp" -o "$out/input_mailbox_compile_only.o"
"$cxx" "${common[@]}" "${includes[@]}" -std=c++20 -DPAINTSPLASH_TARGET_IOS=1 -DPAINTSPLASH_IOS_NATIVE_INPUT=1 -c "$upstream/runtime/src/hle/system_stubs.cpp" -o "$out/title_input_hle_compile_only.o"
"$cxx" "${common[@]}" "${includes[@]}" -std=c++20 -DPAINTSPLASH_TARGET_IOS=1 -DPAINTSPLASH_IOS_NATIVE_INPUT=1 -c "$upstream/runtime/src/hle/mic.cpp" -o "$out/title_mic_hle_compile_only.o"
# If the actual runtime branch has been staged, compile the revised private
# platform/guest memory and real application entry (no title code linked here).
[[ -f "$support/Runtime/PaintSplashIOS/CSIOSApp.mm" ]] || die 'real app entry source missing'
    "$cxx" "${common[@]}" "${includes[@]}" -std=c++20 -DPAINTSPLASH_TARGET_IOS=1 -c "$upstream/runtime/src/platform.cpp" -o "$out/platform_ios_compile_only.o"
    "$cxx" "${common[@]}" "${includes[@]}" -std=c++20 -DPAINTSPLASH_TARGET_IOS=1 -c "$upstream/runtime/src/core.cpp" -o "$out/core_ios_compile_only.o"
    "$cxx" "${common[@]}" "${includes[@]}" -std=c++20 -fobjc-arc -DPAINTSPLASH_TARGET_IOS=1 -c "$support/Runtime/PaintSplashIOS/CSIOSApp.mm" -o "$out/app_entry_compile_only.o"
"$cxx" "${common[@]}" "${includes[@]}" -std=c++20 -DPAINTSPLASH_TARGET_IOS=1 -c "$upstream/runtime/src/recomp/cs_ios_static_loader.cpp" -o "$out/static_loader_compile_only.o"
# Real source-only native page, display and compatibility providers; private
# title hook code is deliberately absent, so these compile independently.
for rel in PaintSplashDisplay/iOS/CSIOSRenderTelemetry.cpp ControlsNative/CSTitlePromptRegistry.cpp ControlsNative/CSTitleControlRows.cpp ControlsNative/CSTitleControlsPage.cpp Runtime/PaintSplashIOS/CSIOSNativeTitlePage.cpp Runtime/Mods/CSIOSContentMods.cpp Runtime/Mods/CSIOSModCompatibility.cpp Runtime/Mods/CSIOSModCatalog.cpp Runtime/Mods/CSIOSNativeModProvider.cpp Timing/TitleMenuBridge/CSIOSNativeModsPage.cpp; do
    "$cxx" "${common[@]}" "${includes[@]}" -std=c++20 -DPAINTSPLASH_TARGET_IOS=1 -DPAINTSPLASH_IOS_NATIVE_INPUT=1 -DCS_IOS_RENDER_TELEMETRY=1 -c "$support/$rel" -o "$out/$(basename "$rel" .cpp)_compile_only.o"
done
"$cxx" "${common[@]}" "${includes[@]}" -std=c++20 -fobjc-arc -DPAINTSPLASH_TARGET_IOS=1 -c "$support/Runtime/PaintSplashIOS/CSIOSTitleVideoBridge.mm" -o "$out/native_video_bridge_compile_only.o"

# Compile Metal code using the actual Xcode Metal toolchain.
xcrun --sdk iphoneos metal -c "$support/Display/CSGamePadDisplay.metal" -o "$out/GamePad.air"
xcrun --sdk iphoneos metallib "$out/GamePad.air" -o "$out/GamePad.metallib"
# Archive real device objects and validate every member before linking.
"$ar" -crs "$out/libCSDeviceSupport.a" "${device_objs[@]}"
python3 -B "$support/Runtime/cmake/check_ios_archive.py" "$out/libCSDeviceSupport.a" --deployment 15.0
"$cxx" "${common[@]}" "${includes[@]}" -std=c++17 -fobjc-arc     "$support/packaging/apple-smoke/DeviceSmoke.mm"     -Wl,-force_load,"$out/libCSDeviceSupport.a" "${frameworks[@]}" -Wl,-map,"$out/device-link.map"     -o "$out/CSDeviceCompileLinkCheck"
xcrun --sdk iphoneos vtool -show-build "$out/CSDeviceCompileLinkCheck"
xcrun --sdk iphoneos otool -L "$out/CSDeviceCompileLinkCheck"
fi
# Independently invoke packaging/apple-swift-controls-smoke.sh for Swift controls
# and genuine PadControls link checking, allowing diagnostics even when native
# C++ compilation fails. The normal all mode preserves that coverage.
if [[ "$stage" == all ]]; then
    bash "$support/packaging/apple-swift-controls-smoke.sh" "$support" "$out/swift-controls"
fi
if [[ "$stage" == all || "$stage" == mods ]]; then
# Optional libarchive interfaces; if supplied, compile the actual archive shim and all Swift mod files.
# A full device library may be supplied, e.g. from build-libarchive-sdk-smoke.sh.
if [[ -n "${CS_ARCHIVE_HEADERS:-}" ]]; then
    [[ -f "$CS_ARCHIVE_HEADERS/archive.h" && -f "$CS_ARCHIVE_HEADERS/archive_entry.h" ]] || die 'libarchive headers missing'
    mkdir "$out/CSArchiveShim"
    cp "$support/ModImport/Sources/CSArchiveShim/include/CSArchiveShim.h" "$out/CSArchiveShim/"
    printf 'module CSArchiveShim { header "CSArchiveShim.h" export * }\n' > "$out/CSArchiveShim/module.modulemap"
    "$clang" "${common[@]}" -std=c11 -I"$CS_ARCHIVE_HEADERS" -I"$out/CSArchiveShim"         -c "$support/ModImport/Sources/CSArchiveShim/CSArchiveShim.c" -o "$out/archive_shim.o"
    "$swift" -target "$target" -sdk "$sdk" -swift-version 5 -I "$out/CSArchiveShim" -I "$support/ModImport/Sources/CSIOSModCompatibilityABI" -module-cache-path "$out/swift-cache"         -emit-library -static -emit-module -emit-module-path "$out/CSModImport.swiftmodule" -module-name CSModImport         "$support"/ModImport/Sources/CSModImport/*.swift -o "$out/libCSModImport.a"
    python3 -B "$support/Runtime/cmake/check_ios_archive.py" "$out/libCSModImport.a" --deployment 15.0
    if [[ -n "${CS_ARCHIVE_LIBRARY:-}" ]]; then
        python3 -B "$support/Runtime/cmake/check_ios_archive.py" "$CS_ARCHIVE_LIBRARY" --deployment 15.0
        # The real ABI-aware Swift module above was compiled against actual C
        # declarations. Its real underlying native providers belong in the full
        # app link. Use a separate portable module for this archive-only probe,
        # without inventing native guest symbols.
        mkdir "$out/mod-portable-link"
        "$swift" -target "$target" -sdk "$sdk" -swift-version 5 -I "$out/CSArchiveShim" -module-cache-path "$out/mod-portable-link/cache" -emit-library -static -emit-module -emit-module-path "$out/mod-portable-link/CSModImport.swiftmodule" -module-name CSModImport "$support"/ModImport/Sources/CSModImport/*.swift -o "$out/mod-portable-link/libCSModImport.a"
        "$swift" -target "$target" -sdk "$sdk" -swift-version 5 -I "$out/mod-portable-link" -I "$out/CSArchiveShim" -L "$out/mod-portable-link"             -module-cache-path "$out/swift-cache" "$support/packaging/apple-smoke/ArchiveModSmoke.swift"             -lCSModImport "$out/archive_shim.o" "$CS_ARCHIVE_LIBRARY" -lz -liconv -framework UIKit             -o "$out/CSModImportLinkCheck"
        xcrun --sdk iphoneos vtool -show-build "$out/CSModImportLinkCheck"
    else
        echo 'Archive and mod import compiled; archive decoder link is intentionally not verified.'
    fi
else
    echo 'Archive and mod import not tested: provide CS_ARCHIVE_HEADERS and optional CS_ARCHIVE_LIBRARY.'
fi
fi
echo 'Code-only iPhoneOS SDK compile/device-link smoke passed for completed stages. No app or title was produced or executed.'

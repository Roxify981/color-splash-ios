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
common=(-target "$target" -isysroot "$sdk" -O2 -Werror=unguarded-availability-new)
includes=(-I"$support/Display" -I"$support/Pointer" -I"$support/Resolution"
    -I"$support/ControlsBridge" -I"$support/ControlsNative" -I"$support/PaintSplashDisplay/iOS" -I"$support/Timing" -I"$support/Timing/PaintSplashAdaptation"
    -I"$support/Timing/TitleMenuBridge" -I"$support/PaintSplashDisplay" -I"$support/Runtime/include"
    -I"$support/Runtime/Mods" -I"$support/Runtime/PaintSplashIOS" -I"$upstream/runtime/include" -I"$upstream/runtime/src"
    -I"$upstream/runtime/src/vk" -I"$upstream/runtime/third_party/cemu" -I"$upstream/runtime/third_party/cemu/Cafe" -I"$upstream/runtime/third_party/fmt/include" -I"$upstream/runtime/third_party/zstd/lib" -I"$upstream/runtime/third_party/lzma920" -I"$vulkan" -I"$volk" -I"$vma" -I"$sdl" -DVK_USE_PLATFORM_METAL_EXT -DVK_NO_PROTOTYPES -DVMA_STATIC_VULKAN_FUNCTIONS=0 -DVMA_DYNAMIC_VULKAN_FUNCTIONS=1 -DVMA_VULKAN_VERSION=1001000)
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
"$cxx" "${common[@]}" "${includes[@]}" -std=c++20 -DPAINTSPLASH_TARGET_IOS=1 -fobjc-arc -c "$support/PaintSplashDisplay/iOS/CSIOSNativeWindow.mm" -o "$out/native_window_compile_only.o"
"$cxx" "${common[@]}" "${includes[@]}" -std=c++20 -DPAINTSPLASH_TARGET_IOS=1 -fobjc-arc -c "$support/PaintSplashDisplay/iOS/CSIOSGamePadView.mm" -o "$out/gamepad_view_compile_only.o"
"$cxx" "${common[@]}" "${includes[@]}" -std=c++17 -c "$support/ControlsNative/CSNativeInputBridge.cpp" -o "$out/native_input_compile_only.o"
"$cxx" "${common[@]}" "${includes[@]}" -std=c++20 -DPAINTSPLASH_IOS_NATIVE_INPUT=1 -c "$support/ControlsNative/CSControlsMailbox.cpp" -o "$out/input_mailbox_compile_only.o"
# Actual native page/registry/compatibility adapters, no private title hook source.
for row in \
  ControlsNative/CSTitlePromptRegistry.cpp \
  ControlsNative/CSTitleControlRows.cpp \
  ControlsNative/CSTitleControlsPage.cpp \
  Runtime/PaintSplashIOS/CSIOSNativeTitlePage.cpp \
  Runtime/Mods/CSIOSContentMods.cpp \
  Runtime/Mods/CSIOSModCompatibility.cpp \
  Runtime/Mods/CSIOSModCatalog.cpp \
  Timing/TitleMenuBridge/CSIOSNativeModsPage.cpp; do
    stem="$(basename "$row" .cpp)"
    "$cxx" "${common[@]}" "${includes[@]}" -std=c++20 -DPAINTSPLASH_TARGET_IOS=1 -DPAINTSPLASH_IOS_NATIVE_INPUT=1 -c "$support/$row" -o "$out/$stem.o"
done
"$cxx" "${common[@]}" "${includes[@]}" -std=c++20 -DPAINTSPLASH_TARGET_IOS=1 -fobjc-arc -c "$support/Runtime/PaintSplashIOS/CSIOSTitleVideoBridge.mm" -o "$out/title_video_bridge_compile_only.o"
"$cxx" "${common[@]}" "${includes[@]}" -std=c++20 -DPAINTSPLASH_TARGET_IOS=1 -DPAINTSPLASH_IOS_NATIVE_INPUT=1 -c "$upstream/runtime/src/hle/system_stubs.cpp" -o "$out/title_input_hle_compile_only.o"
"$cxx" "${common[@]}" "${includes[@]}" -std=c++20 -DPAINTSPLASH_TARGET_IOS=1 -DPAINTSPLASH_IOS_NATIVE_INPUT=1 -c "$upstream/runtime/src/hle/mic.cpp" -o "$out/title_mic_hle_compile_only.o"
# If the actual runtime branch has been staged, compile the revised private
# platform/guest memory and real application entry (no title code linked here).
[[ -f "$support/Runtime/PaintSplashIOS/CSIOSApp.mm" ]] || die 'real app entry source missing'
    "$cxx" "${common[@]}" "${includes[@]}" -std=c++20 -DPAINTSPLASH_TARGET_IOS=1 -c "$upstream/runtime/src/platform.cpp" -o "$out/platform_ios_compile_only.o"
    "$cxx" "${common[@]}" "${includes[@]}" -std=c++20 -DPAINTSPLASH_TARGET_IOS=1 -c "$upstream/runtime/src/core.cpp" -o "$out/core_ios_compile_only.o"
    "$cxx" "${common[@]}" "${includes[@]}" -std=c++20 -fobjc-arc -DPAINTSPLASH_TARGET_IOS=1 -c "$support/Runtime/PaintSplashIOS/CSIOSApp.mm" -o "$out/app_entry_compile_only.o"
"$cxx" "${common[@]}" "${includes[@]}" -std=c++20 -DPAINTSPLASH_TARGET_IOS=1 -c "$upstream/runtime/src/recomp/cs_ios_static_loader.cpp" -o "$out/static_loader_compile_only.o"

# Compile Metal code using the actual Xcode Metal toolchain.
xcrun --sdk iphoneos metal -c "$support/Display/CSGamePadDisplay.metal" -o "$out/GamePad.air"
xcrun --sdk iphoneos metallib "$out/GamePad.air" -o "$out/GamePad.metallib"
# Archive real device objects and validate every member before linking.
"$ar" -crs "$out/libCSDeviceSupport.a" "${device_objs[@]}"
python3 -B "$support/Runtime/cmake/check_ios_archive.py" "$out/libCSDeviceSupport.a" --deployment 15.0
"$cxx" "${common[@]}" "${includes[@]}" -std=c++17 -fobjc-arc     "$support/packaging/apple-smoke/DeviceSmoke.mm"     -Wl,-force_load,"$out/libCSDeviceSupport.a" "${frameworks[@]}" -Wl,-map,"$out/device-link.map"     -o "$out/CSDeviceCompileLinkCheck"
xcrun --sdk iphoneos vtool -show-build "$out/CSDeviceCompileLinkCheck"
xcrun --sdk iphoneos otool -L "$out/CSDeviceCompileLinkCheck"
# Build the actual Swift controls module, using the real C reducer as a Clang module.
mkdir "$out/PadInputState"
cp "$support/PadControls/Sources/PadInputState/include/PadInputState.h" "$out/PadInputState/"
printf 'module PadInputState { header "PadInputState.h" export * }\n' > "$out/PadInputState/module.modulemap"
"$clang" "${common[@]}" -std=c11 -I"$out/PadInputState"     -c "$support/PadControls/Sources/PadInputState/PadInputState.c" -o "$out/pad_input.o"
"$swift" -target "$target" -sdk "$sdk" -swift-version 5 -I "$out/PadInputState" -module-cache-path "$out/swift-cache"     -emit-library -static -emit-module -emit-module-path "$out/PadControls.swiftmodule" -module-name PadControls     "$support"/PadControls/Sources/PadControls/*.swift -o "$out/libPadControls.a"
python3 -B "$support/Runtime/cmake/check_ios_archive.py" "$out/libPadControls.a" --deployment 15.0
"$swift" -target "$target" -sdk "$sdk" -swift-version 5 -I "$out" -I "$out/PadInputState" -L "$out"     -module-cache-path "$out/swift-cache" "$support/packaging/apple-smoke/PadControlsSmoke.swift"     -lPadControls "$out/pad_input.o" -framework UIKit -framework GameController -o "$out/CSSwiftControlsLinkCheck"
xcrun --sdk iphoneos vtool -show-build "$out/CSSwiftControlsLinkCheck"
# Compile Swift attachment itself against real PadControls and native C headers.
"$swift" -target "$target" -sdk "$sdk" -swift-version 5 -I "$out" -I "$out/PadInputState"     -Xcc -I"$support/ControlsNative" -Xcc -I"$support/ControlsBridge" -Xcc -I"$support/Runtime/PaintSplashIOS" -Xcc -I"$support/Timing/TitleMenuBridge"     -import-objc-header "$support/ControlsNative/CSNativeInputBridging.h" -module-cache-path "$out/swift-cache"     -emit-library -static -emit-module -emit-module-path "$out/CSNativeInput.swiftmodule" -emit-objc-header -emit-objc-header-path "$out/CSNativeInput-Swift.h" -module-name CSNativeInput     "$support/ControlsNative/CSIOSInputCoordinator.swift" "$support/ControlsNative/CSIOSAccessoryDriver.swift" -o "$out/libCSNativeInput.a"
python3 -B "$support/Runtime/cmake/check_ios_archive.py" "$out/libCSNativeInput.a" --deployment 15.0
# Real Swift coordinator + genuine control bridges, with one original toy
# title-side prompt callback solely to close the test executable link. This
# fixture must never enter the actual game target or claim title functionality.
"$cxx" "${common[@]}" "${includes[@]}" -std=c++20 -c "$support/packaging/apple-smoke/InputPromptFixture.cpp" -o "$out/prompt_fixture.o"
"$swift" -target "$target" -sdk "$sdk" -swift-version 5 -parse-as-library -I "$out" -I "$out/PadInputState" -L "$out" \
    -module-cache-path "$out/swift-cache" "$support/packaging/apple-smoke/NativeInputSmoke.swift" \
    -lCSNativeInput -lPadControls "$out/pad_input.o" \
    "$out/native_input_compile_only.o" "$out/input_mailbox_compile_only.o" "$out/CSTitlePromptRegistry.o" \
    "$out/CSTitleControlRows.o" "$out/CSIOSNativeTitlePage.o" "$out/prompt_fixture.o" \
    "$out/input.o" "$out/accessories.o" "$out/pointer.o" -lc++ \
    -framework UIKit -framework Foundation -framework GameController -framework CoreHaptics -framework AVFoundation \
    -o "$out/CSNativeInputLinkCheck"
xcrun --sdk iphoneos vtool -show-build "$out/CSNativeInputLinkCheck"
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
    # Fail if the production conditional Swift ABI silently compiled out.
    xcrun --sdk iphoneos nm -gU "$out/libCSModImport.a" > "$out/mod-swift-symbols.txt"
    grep -Eq '[[:space:]]_cs_ios_scan_dropped_mods_at_boot$' "$out/mod-swift-symbols.txt"
    grep -Eq '[[:space:]]_cs_ios_schedule_dropped_mods_scan$' "$out/mod-swift-symbols.txt"
    if [[ -n "${CS_ARCHIVE_LIBRARY:-}" ]]; then
        python3 -B "$support/Runtime/cmake/check_ios_archive.py" "$CS_ARCHIVE_LIBRARY" --deployment 15.0
        "$swift" -target "$target" -sdk "$sdk" -swift-version 5 -I "$out" -I "$out/CSArchiveShim" -I "$support/ModImport/Sources/CSIOSModCompatibilityABI" -L "$out"             -module-cache-path "$out/swift-cache" "$support/packaging/apple-smoke/ArchiveModSmoke.swift"             -lCSModImport "$out/archive_shim.o" "$CS_ARCHIVE_LIBRARY" "$out/CSIOSContentMods.o" "$out/CSIOSModCompatibility.o" "$out/CSIOSModCatalog.o" -lc++ -lz -liconv -framework UIKit             -o "$out/CSModImportLinkCheck"
        xcrun --sdk iphoneos vtool -show-build "$out/CSModImportLinkCheck"
    else
        echo 'Archive and mod import compiled; archive decoder link is intentionally not verified.'
    fi
else
    echo 'Archive and mod import not tested: provide CS_ARCHIVE_HEADERS and optional CS_ARCHIVE_LIBRARY.'
fi
echo 'Code-only iPhoneOS SDK compile/device-link smoke passed for completed stages. No app or title was produced or executed.'

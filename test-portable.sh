#!/usr/bin/env bash
# Run only the original, portable scaffold tests; no network or game required.
set -euo pipefail
cd -- "$(dirname -- "$0")"
build=$(mktemp -d "${TMPDIR:-/tmp}/color-splash-qa.XXXXXXXX")
trap 'rm -f -- "$build"/{host,clock,clock-host,joined,viewport,input,scale,cache,policy,bridge,pointer,archive-importer.so,title-mods,mod-overlay,mods-integration,title-settings,title-renderer,guest-pointer,pointer.o,display-adapter,scale.o,viewport.o,native-mailbox,native-input,native-accessories,native-prompts,native-modmount,native-page,native-controls-page,native-mod-page,native-mod-provider,native-menu-input-priority,battle-button-mode,battle-keyboard,native-save}; rmdir -- "$build"' EXIT
export PYTHONDONTWRITEBYTECODE=1
cxx=("${CXX:-c++}" -std=c++17 -Wall -Wextra -Werror -pedantic)
cc=("${CC:-cc}" -std=c11 -Wall -Wextra -Werror -pedantic)
"${cxx[@]}" -IRuntime/include Runtime/tests/host_test.cpp -o "$build/host"
"$build/host"
"${cxx[@]}" Timing/tests/clock_tests.cpp -o "$build/clock"
"$build/clock"
"${cxx[@]}" -IRuntime/include Timing/tests/host_clock_integration.cpp -o "$build/clock-host"
"$build/clock-host"
"${cxx[@]}" -IRuntime/include -ITiming QA/test_runtime_timing.cpp -o "$build/joined"
"$build/joined"
"${cc[@]}" Display/CSViewport.c Display/test_viewport.c -lm -o "$build/viewport"
"$build/viewport"
"${cc[@]}" -IPadControls/Sources/PadInputState/include PadControls/Tests/input.c PadControls/Sources/PadInputState/PadInputState.c -o "$build/input"
"$build/input"
"${cc[@]}" Resolution/CSRenderScale.c Resolution/test_scale.c -lm -o "$build/scale"
"$build/scale"
"${cc[@]}" -IResolution -c Resolution/CSRenderScale.c -o "$build/scale.o"
"${cc[@]}" -IDisplay -c Display/CSViewport.c -o "$build/viewport.o"
"${cxx[@]}" -IPaintSplashDisplay/tests/stubs -IResolution -IDisplay PaintSplashDisplay/tests/adapter_test.cpp "$build/scale.o" "$build/viewport.o" -o "$build/display-adapter"
"$build/display-adapter"
"${cxx[@]}" -pthread -IRuntime/include Runtime/tests/asset_read_ahead_test.cpp -o "$build/cache"
"$build/cache"
"${cxx[@]}" Timing/PaintSplashAdaptation/tests/policy_test.cpp -o "$build/policy"
"$build/policy"
if [[ -n "${PAINT_SPLASH_INPUT_INCLUDE:-}" ]]; then
    "${cc[@]}" -IPointer -c Pointer/CSPointerArbiter.c -o "$build/pointer.o"
    "${cxx[@]}" -pthread -IPointer -I"$PAINT_SPLASH_INPUT_INCLUDE" ControlsBridge/CSPaintInput.cpp ControlsBridge/test_paint_input.cpp "$build/pointer.o" -o "$build/bridge"
    "${cxx[@]}" -pthread -IPointer -IControlsBridge -I"$PAINT_SPLASH_INPUT_INCLUDE" ControlsBridge/CSPaintInput.cpp QA/test_guest_pointer.cpp "$build/pointer.o" -o "$build/guest-pointer"
    "$build/guest-pointer"
    "$build/bridge"
    "${cxx[@]}" -pthread -IPointer -IControlsBridge -I"$PAINT_SPLASH_INPUT_INCLUDE" ControlsBridge/CSPaintInput.cpp ControlsBridge/test_battle_keyboard.cpp "$build/pointer.o" -o "$build/battle-keyboard"
    "$build/battle-keyboard"
    if [[ -f ControlsNative/Tests/test_native.cpp && -f "$PAINT_SPLASH_INPUT_INCLUDE/battle_marks.h" ]]; then
        "${cxx[@]}" -pthread -IControlsNative -IControlsBridge -IPointer -I"$PAINT_SPLASH_INPUT_INCLUDE" ControlsNative/CSNativeInputBridge.cpp ControlsBridge/CSPaintInput.cpp ControlsNative/Tests/test_native.cpp "$build/pointer.o" -o "$build/native-input"
        "$build/native-input"
    fi
    if [[ -f ControlsNative/Tests/test_accessories.cpp && -f "$PAINT_SPLASH_INPUT_INCLUDE/android/jni_bridge.h" ]]; then
        "${cxx[@]}" -pthread -DPAINTSPLASH_IOS_NATIVE_INPUT=1 -IControlsNative -IControlsBridge -IPointer -I"$PAINT_SPLASH_INPUT_INCLUDE" ControlsNative/CSIOSAccessories.cpp ControlsBridge/CSPaintInput.cpp ControlsNative/Tests/test_accessories.cpp "$build/pointer.o" -o "$build/native-accessories"
        "$build/native-accessories"
    fi
else
    echo "Skipping optional ControlsBridge test: set PAINT_SPLASH_INPUT_INCLUDE to the matching local upstream runtime/src directory."
fi
if [[ -f ControlsNative/Tests/test_mailbox.cpp ]]; then
    "${cxx[@]}" -pthread -IControlsNative ControlsNative/CSControlsMailbox.cpp ControlsNative/Tests/test_mailbox.cpp -o "$build/native-mailbox"
    "$build/native-mailbox"
fi
if [[ -f ControlsNative/Tests/test_prompt_registry.cpp ]]; then
    "${cxx[@]}" -pthread -IControlsNative ControlsNative/CSTitlePromptRegistry.cpp ControlsNative/Tests/test_prompt_registry.cpp -o "$build/native-prompts"
    "$build/native-prompts"
fi
if [[ -f Runtime/PaintSplashIOS/native_page_test.cpp ]]; then
    "${cxx[@]}" -pthread -IRuntime/PaintSplashIOS Runtime/PaintSplashIOS/CSIOSNativeTitlePage.cpp Runtime/PaintSplashIOS/native_page_test.cpp -o "$build/native-page"
    "$build/native-page"
fi
"${cxx[@]}" -IRuntime/PaintSplashIOS Runtime/PaintSplashIOS/battle_button_mode_test.cpp -o "$build/battle-button-mode"
"$build/battle-button-mode"
"${cxx[@]}" -IRuntime/PaintSplashIOS Runtime/PaintSplashIOS/native_save_test.cpp -o "$build/native-save"
"$build/native-save"
if [[ -f Runtime/PaintSplashIOS/native_menu_input_priority_test.cpp ]]; then
    "${cxx[@]}" -IRuntime/PaintSplashIOS Runtime/PaintSplashIOS/native_menu_input_priority_test.cpp -o "$build/native-menu-input-priority"
    "$build/native-menu-input-priority"
fi
if [[ -f ControlsNative/Tests/test_title_controls_page.cpp ]]; then
    "${cxx[@]}" -pthread -DPAINTSPLASH_IOS_NATIVE_INPUT=1 -IControlsNative -ITiming/TitleMenuBridge -IRuntime/PaintSplashIOS ControlsNative/CSControlsMailbox.cpp ControlsNative/CSTitleControlRows.cpp ControlsNative/CSTitleControlsPage.cpp Runtime/PaintSplashIOS/CSIOSNativeTitlePage.cpp ControlsNative/Tests/test_title_controls_page.cpp -o "$build/native-controls-page"
    "$build/native-controls-page"
fi
if [[ -f Timing/TitleMenuBridge/tests/native_mods_page_test.cpp ]]; then
    "${cxx[@]}" -pthread -ITiming/TitleMenuBridge -IRuntime/PaintSplashIOS Timing/TitleMenuBridge/CSIOSNativeModsPage.cpp Runtime/PaintSplashIOS/CSIOSNativeTitlePage.cpp Timing/TitleMenuBridge/tests/native_mods_page_test.cpp -o "$build/native-mod-page"
    "$build/native-mod-page"
fi
if [[ -f Timing/TitleMenuBridge/tests/native_mod_provider_test.cpp ]]; then
    "${cxx[@]}" -pthread -ITiming/TitleMenuBridge -IRuntime/Mods -IRuntime/PaintSplashIOS Runtime/Mods/CSIOSNativeModProvider.cpp Timing/TitleMenuBridge/CSIOSNativeModsPage.cpp Runtime/PaintSplashIOS/CSIOSNativeTitlePage.cpp Timing/TitleMenuBridge/tests/native_mod_provider_test.cpp -o "$build/native-mod-provider"
    "$build/native-mod-provider"
fi
echo "Testing IPA structure validator with synthetic headers, not a game IPA."
"${cc[@]}" Pointer/CSPointerArbiter.c Pointer/test_pointer.c -lm -o "$build/pointer"
"$build/pointer"
python3 -B packaging/test_validate_device_ipa.py
python3 -B -m unittest discover -s packaging/tests -p 'test_*.py'
"${cxx[@]}" -IResolution Timing/TitleMenuBridge/tests/title_video_test.cpp -o "$build/title-settings"
"$build/title-settings"
"${cxx[@]}" -IResolution -IDisplay -IPaintSplashDisplay -IPaintSplashDisplay/tests/stubs Timing/TitleMenuBridge/tests/renderer_adapter_test.cpp "$build/scale.o" "$build/viewport.o" -o "$build/title-renderer"
"$build/title-renderer"
"${cxx[@]}" -pthread Runtime/Mods/mod_overlay_test.cpp -o "$build/mod-overlay"
if [[ -f Runtime/Mods/ios_mount_test.cpp ]]; then
    "${cxx[@]}" -pthread -IRuntime/Mods Runtime/Mods/CSIOSContentMods.cpp Runtime/Mods/ios_mount_test.cpp -o "$build/native-modmount"
    "$build/native-modmount"
fi
"$build/mod-overlay"
"${cxx[@]}" -pthread Timing/TitleMenuBridge/tests/title_mod_actions_test.cpp -o "$build/title-mods"
"$build/title-mods"
"${cxx[@]}" -pthread -IRuntime/Mods -ITiming/TitleMenuBridge QA/test_guest_mod_settings.cpp -o "$build/mods-integration"
"$build/mods-integration"
python3 -B -m unittest discover -s Runtime/tests -p 'test_*.py'
python3 -B -m unittest discover -s QA -p 'test_*.py'
bash -n packaging/archive-device.sh
bash -n packaging/prepare-icon.sh
python3 - <<'PY'
from pathlib import Path
import plistlib
assert 'INFOPLIST_KEY_CFBundleDisplayName = Paper Mario: Color Splash' in Path('packaging/GameIdentity.xcconfig').read_text().splitlines()
with open('packaging/ProMotionInfo.plist','rb') as f:
    assert plistlib.load(f)['CADisableMinimumFrameDurationOnPhone'] is True
PY
if [[ -n "${CS_ARCHIVE_HEADERS:-}" && -n "${CS_ARCHIVE_LIBRARY:-}" ]]; then
    shared=-shared
    if [[ "$(uname -s)" == Darwin ]]; then shared=-dynamiclib; fi
    "${cc[@]}" -fPIC "$shared" -I"$CS_ARCHIVE_HEADERS" -IModImport/Sources/CSArchiveShim/include ModImport/Sources/CSArchiveShim/CSArchiveShim.c "$CS_ARCHIVE_LIBRARY" -o "$build/archive-importer.so"
    python3 -B QA/check_archive_shim.py "$build/archive-importer.so"
else
    echo "Skipping optional real archive reader test: set CS_ARCHIVE_HEADERS and CS_ARCHIVE_LIBRARY to the matching local libarchive development header directory and library file."
fi
echo 'Portable scaffold checks passed. No Apple/game code executed.'

#!/usr/bin/env bash
# Explicit real device executable link stage, not installable title package.
# Use only on an authorized private build host with owner-verified binding.
# No Game tree, icon, IPA, signing credentials, network, or remote publishing.
set -euo pipefail
umask 077
die() { printf 'Private binary link: %s\n' "$*" >&2; exit 1; }
[[ $# == 9 ]] || die 'usage: configure-private-binary-link.sh SUPPORT_ROOT PATCHED_UPSTREAM AOT.a MOLTENVK_DYNAMIC.xcframework DEPENDENCIES.cmake PRIVATE_NATIVE_SETTINGS_DIR LINK_BINDING.json Info.plist NEW_OUTPUT_DIR'
[[ "$(uname -s)" == Darwin ]] || die 'requires actual Mac/Xcode iPhoneOS SDK'
support=$(cd "$1" && pwd -P); upstream=$(cd "$2" && pwd -P)
aot=$3; mvk=$4; deps=$5; settings=$6; binding=$7; plist=$8; out=$9
minimum=${CS_IOS_DEPLOYMENT_TARGET:-15.0}; bundle=${CS_IOS_BUNDLE_ID:-}
[[ "$bundle" =~ ^[A-Za-z0-9-]+(\.[A-Za-z0-9-]+)+$ && "$minimum" =~ ^[0-9]+\.[0-9]+(\.[0-9]+)?$ ]] || die 'require intended normal bundle ID and valid device minimum'
[[ ! -e "$out" && ! -L "$out" ]] || die 'fresh private link output required'
[[ "$(git -C "$upstream" rev-parse HEAD)" == c0ccf4b74c224f4e2957e64863a008fbdd6612cc ]] || die 'pinned reviewed public source worktree required'
[[ -f "$aot" && -d "$mvk" && -f "$deps" && -d "$settings" && -f "$binding" && -f "$plist" ]] || die 'required exact private link input missing'
[[ -f "$support/Runtime/PaintSplashIOS/CSIOSFrontend.cmake" && -f "$support/Runtime/PaintSplashIOS/private_link_binding.py" ]] || die 'reviewed native frontend and binding verifier required'
grep -Fq 'CS_IOS_PRIVATE_BINARY_LINK_ONLY' "$support/Runtime/PaintSplashIOS/CSIOSRuntime.cmake" || die 'actual binary-only runtime gate missing'
grep -Fq 'cs_native_settings_override_text' "$upstream/runtime/src/battle_marks.cpp" && \
  grep -Fq 'CS_NATIVE_TITLE_SETTINGS' "$upstream/runtime/src/battle_marks.cpp" || die 'matching merged private native Settings/prompt patch required'
aot=$(cd "$(dirname "$aot")" && pwd -P)/$(basename "$aot")
mvk=$(cd "$mvk" && pwd -P); deps=$(cd "$(dirname "$deps")" && pwd -P)/$(basename "$deps")
settings=$(cd "$settings" && pwd -P); binding=$(cd "$(dirname "$binding")" && pwd -P)/$(basename "$binding")
plist=$(cd "$(dirname "$plist")" && pwd -P)/$(basename "$plist")
xcrun --sdk iphoneos --show-sdk-path >/dev/null
python3 -B "$support/Runtime/PaintSplashIOS/private_link_binding.py" verify --archive "$aot" --settings "$settings" --binding "$binding" --inspect-device-nm >/dev/null
python3 -B "$support/Runtime/cmake/check_ios_archive.py" "$aot" --deployment "$minimum" >/dev/null
python3 -B "$support/packaging/check_mvk_xcframework.py" "$mvk" --deployment "$minimum" >/dev/null
python3 -B - "$plist" <<'PY'
import plistlib,sys
with open(sys.argv[1],'rb') as f: p=plistlib.load(f)
assert p.get('CFBundleDisplayName')=='Paper Mario: Color Splash'
assert 'UIApplicationSceneManifest' not in p
assert all(p.get(k) is True for k in ('CADisableMinimumFrameDurationOnPhone','UIFileSharingEnabled','LSSupportsOpeningDocumentsInPlace'))
PY
mkdir -m 700 "$out"; out=$(cd "$out" && pwd -P)
cmake -S "$upstream" -B "$out/project" -G Xcode \
  -DCMAKE_SYSTEM_NAME=iOS -DCMAKE_OSX_SYSROOT=iphoneos -DCMAKE_OSX_ARCHITECTURES=arm64 \
  -DCMAKE_OSX_DEPLOYMENT_TARGET="$minimum" -DCMAKE_XCODE_ATTRIBUTE_PRODUCT_BUNDLE_IDENTIFIER="$bundle" \
  -DCMAKE_XCODE_ATTRIBUTE_LD_GENERATE_MAP_FILE=YES -DCMAKE_XCODE_ATTRIBUTE_CODE_SIGNING_ALLOWED=NO \
  -DFETCHCONTENT_FULLY_DISCONNECTED=ON -DCS_SUPPORT_DIR="$support" -DCS_AOT_ARCHIVE="$aot" \
  -DCS_MOLTENVK_XCFRAMEWORK="$mvk" -DCS_IOS_DEPENDENCIES_CMAKE="$deps" \
  -DCS_IOS_NATIVE_SETTINGS_DIR="$settings" -DCS_IOS_INFO_PLIST="$plist" \
  -DCS_IOS_PRIVATE_BINARY_LINK_ONLY=ON -DCS_IOS_LINK_BINDING="$binding"
[[ -f "$out/project/CS_PRIVATE_BINARY_LINK_ONLY.txt" ]] || die 'binary-only marker missing; do not package or export'
printf 'Genuine private binary-link-only Xcode project configured. No title payload, icon, signing or IPA.\n'

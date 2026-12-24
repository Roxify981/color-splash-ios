#!/usr/bin/env bash
# Audited public patch application only. No private hook source enters this stage.
set -euo pipefail
[[ $# == 2 ]] || exit 64
support=$(cd "$1" && pwd -P); upstream=$(cd "$2" && pwd -P)
[[ "$(git -C "$upstream" rev-parse HEAD)" == c0ccf4b74c224f4e2957e64863a008fbdd6612cc ]]
[[ -z "$(git -C "$upstream" status --porcelain --untracked-files=all)" ]]
python3 -B "$support/TitleAOT/patch_pinned.py" "$upstream"
for rel in Patches/0001-ios-input-prompt-source.patch Patches/0002-ios-optional-mic-level.patch \
  PaintSplashDisplay/iOS/0001-ios-native-window.patch \
  PaintSplashDisplay/iOS/0002-ios-render-budget-telemetry.patch \
  PaintSplashDisplay/iOS/0003-ios-framegen-allocation-fallback.patch \
  Runtime/PaintSplashIOS/0001-ios-platform-aot-bootstrap.patch \
  Runtime/Mods/0001-ios-content-only-mount.patch \
  Runtime/PaintSplashIOS/0002-ios-native-save-durability.patch; do
  test -f "$support/$rel"; git -C "$upstream" apply --check "$support/$rel"; git -C "$upstream" apply "$support/$rel"
done
git -C "$upstream" diff --check
# Do not apply separate 0003 PUA patch: matching private merged native Settings/
# tutorial/keyboard/controller patch is verified and applied only after decrypt.

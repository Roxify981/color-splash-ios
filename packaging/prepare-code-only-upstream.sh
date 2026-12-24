#!/usr/bin/env bash
# Apply explicitly supplied source patches only to a disposable pinned public
# upstream checkout used for title-free compilation. Never touches a remote.
set -euo pipefail
[[ $# == 2 ]] || { echo 'usage: prepare-code-only-upstream.sh SUPPORT_ROOT DISPOSABLE_UPSTREAM' >&2; exit 64; }
support=$(cd "$1" && pwd -P); upstream=$(cd "$2" && pwd -P)
[[ "$(git -C "$upstream" rev-parse HEAD)" == c0ccf4b74c224f4e2957e64863a008fbdd6612cc ]]
[[ -z "$(git -C "$upstream" status --porcelain)" ]] || { echo 'upstream smoke checkout must be clean and disposable' >&2; exit 1; }
python3 -B "$support/TitleAOT/patch_pinned.py" "$upstream"
shopt -s nullglob
patches=("$support/Patches/0001-ios-input-prompt-source.patch" "$support/Patches/0002-ios-optional-mic-level.patch" "$support/PaintSplashDisplay/iOS/0001-ios-native-window.patch")
runtime=("$support/Runtime/PaintSplashIOS/"*.patch)
[[ ${#runtime[@]} -gt 0 ]] || { echo 'actual iOS runtime patch missing' >&2; exit 1; }
patches+=("${runtime[@]}" "$support/Runtime/Mods/0001-ios-content-only-mount.patch")
for p in "${patches[@]}"; do
    [[ -f "$p" ]] || { echo 'expected code-only patch is missing' >&2; exit 1; }
    git -C "$upstream" apply --check "$p"
    git -C "$upstream" apply "$p"
    printf 'Applied audited source patch %s to disposable pinned checkout.\n' "$(basename "$p")"
done
git -C "$upstream" diff --check


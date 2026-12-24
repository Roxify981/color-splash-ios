#!/usr/bin/env bash
# Apply explicitly supplied source patches only to a disposable pinned public
# upstream checkout used for title-free compilation. Never touches a remote.
set -euo pipefail
[[ $# == 2 ]] || { echo 'usage: prepare-code-only-upstream.sh SUPPORT_ROOT DISPOSABLE_UPSTREAM' >&2; exit 64; }
support=$(cd "$1" && pwd -P); upstream=$(cd "$2" && pwd -P)
[[ "$(git -C "$upstream" rev-parse HEAD)" == c0ccf4b74c224f4e2957e64863a008fbdd6612cc ]]
[[ -z "$(git -C "$upstream" status --porcelain)" ]] || { echo 'upstream smoke checkout must be clean and disposable' >&2; exit 1; }
# Same exact public patch plan as actual binary-only link; no private hooks.
bash "$support/packaging/prepare-public-binary-link-upstream.sh" "$support" "$upstream"

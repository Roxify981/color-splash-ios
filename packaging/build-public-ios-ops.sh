#!/usr/bin/env bash
# Guest-neutral LLVM bitcode only, built from the verified public MPL source.
# No game/archive/manifest path operand, credentials, remote action, or upload.
set -euo pipefail
umask 077
die() { printf 'Public iOS ops: %s\n' "$*" >&2; exit 1; }
[[ $# == 4 ]] || die 'usage: build-public-ios-ops.sh SUPPORT_ROOT CLEAN_PINNED_PUBLIC_CHECKOUT LLVM20_BIN NEW_OUTPUT_DIR'
[[ "$(uname -s)" == Darwin ]] || die 'requires a Mac with genuine iPhoneOS SDK'
support=$(cd "$1" && pwd -P); upstream=$(cd "$2" && pwd -P); llvm=$(cd "$3" && pwd -P)
out=$4
[[ ! -e "$out" && ! -L "$out" ]] || die 'use a fresh output directory'
pin=c0ccf4b74c224f4e2957e64863a008fbdd6612cc
[[ "$(git -C "$upstream" rev-parse HEAD)" == "$pin" ]] || die 'unexpected upstream source revision'
[[ -z "$(git -C "$upstream" status --porcelain --untracked-files=all)" ]] || die 'use a clean, disposable public source checkout (no title files)'
[[ -x "$llvm/clang" && -x "$llvm/llvm-dis" && -x "$llvm/llvm-config" ]] || die 'provide exact LLVM 20.1.8 toolchain bin directory'
[[ "$("$llvm/llvm-config" --version)" == 20.1.8 ]] || die 'LLVM version must match private host AOT compiler 20.1.8'
clang_version=$("$llvm/clang" --version)
[[ "$clang_version" =~ clang[[:space:]]version[[:space:]]20\.1\.8([^0-9.]|$) ]] || die 'use LLVM clang 20.1.8, not Apple clang with unrelated bitcode version'
sdk=$(xcrun --sdk iphoneos --show-sdk-path)
sdk_version=$(xcrun --sdk iphoneos --show-sdk-version)
[[ -d "$sdk" ]] || die 'iPhoneOS SDK not available'
# This exact patch helper verifies individual pinned public source hashes before
# adding the target and dynamic guest memory declaration. No title is needed.
python3 -B "$support/TitleAOT/patch_pinned.py" "$upstream"
mkdir -m 700 "$out"
out=$(cd "$out" && pwd -P)
"$llvm/clang" -target arm64-apple-ios15.0 -isysroot "$sdk" \
  -DPAINTSPLASH_TARGET_IOS=1 -O2 -ffp-contract=off -fno-strict-aliasing -fwrapv \
  -I "$upstream/runtime/include" -emit-llvm -c "$upstream/runtime/src/recomp/ops.c" -o "$out/ops-ios15.bc"
"$llvm/llvm-dis" "$out/ops-ios15.bc" -o "$out/ops-ios15.ll"
python3 -B "$support/packaging/check-public-ios-ops.py" "$out/ops-ios15.ll"
rm -- "$out/ops-ios15.ll"
python3 -B - "$upstream" "$out" "$pin" "$sdk_version" <<'PY'
import hashlib,json,pathlib,sys
src,out=map(pathlib.Path,sys.argv[1:3])
files=('runtime/src/recomp/ops.c','runtime/include/ppc.h','runtime/include/ppc_nan.h')
def sha(p): return hashlib.sha256(p.read_bytes()).hexdigest()
result={'upstream':sys.argv[3],'llvm':'20.1.8','iphoneos_sdk_version':sys.argv[4],
        'target':'arm64-apple-ios15.0','inputs':{p:sha(src/p) for p in files},
        'output':'ops-ios15.bc','output_size_bytes':(out/'ops-ios15.bc').stat().st_size,
        'output_sha256':sha(out/'ops-ios15.bc')}
(out/'provenance.json').write_text(json.dumps(result,sort_keys=True,indent=2)+'\n')
print('Guest-neutral iPhoneOS bitcode verified:',result['output_size_bytes'],'bytes')
PY
# Publish only exact named public outputs if separately authorized. Never send
# the checkout, generated IR logs, SDK, private AOT outputs, or title code.

#!/usr/bin/env bash
# Actual iPhoneOS static archive and linked original toy functions only.
# No protected executable, guest boot, device operation or IPA.
set -euo pipefail
[[ $# == 3 ]] || { echo 'usage: apple-aot-fixture.sh SUPPORT_ROOT PATCHED_PUBLIC_UPSTREAM NEW_OUTPUT_DIR' >&2; exit 64; }
[[ "$(uname -s)" == Darwin ]] || { echo 'requires macOS Xcode device SDK' >&2; exit 1; }
support=$(cd "$1" && pwd -P); upstream=$(cd "$2" && pwd -P)
out=$3; [[ ! -e "$out" && ! -L "$out" ]]
mkdir -m 700 "$out"; out=$(cd "$out" && pwd -P)
sdk=$(xcrun --sdk iphoneos --show-sdk-path)
python3 -B "$support/TitleAOT/tests/test_archive_members.py"
# The actual offline table builder consumes real device objects, even for this toy.
xcrun --sdk iphoneos clang++ -target arm64-apple-ios15.0 -isysroot "$sdk" -std=c++17 \
    -DPAINTSPLASH_TARGET_IOS=1 -mcpu=generic -O2 -I"$upstream/runtime/include" \
    -c "$support/packaging/apple-smoke/AOTDeviceFixture.cpp" -o "$out/toy.o"
python3 -B - "$out" <<'PY'
import hashlib,pathlib,sys
out=pathlib.Path(sys.argv[1]);toy=out/"toy.o";data=toy.read_bytes()
name="m_"+"0"*40+"_"+hashlib.sha1(data).hexdigest()[:16]+".o"
toy.rename(out/name)
lines=["CS_AOT_V1","target arm64-apple-ios15.0","rpx "+"a"*64,
       "entry 00001000","patch "+"b"*64,
       "function 00001000 f_00009000","function 00002000 f_E00002000",
       "import 00003000 00003000 1 imp_fake_Add 66616b65 416464",
       "import 00004000 00005000 0 - 746f79 64617461","object "+name]
(out/"cs-aot-manifest.txt").write_text("\n".join(lines)+"\n")
PY
python3 -B "$support/TitleAOT/archive_ios.py" "$out/cs-aot-manifest.txt" "$upstream" "$out/fixture-aot.a"
python3 -B "$support/Runtime/cmake/check_ios_archive.py" "$out/fixture-aot.a" --deployment 15.0
xcrun --sdk iphoneos clang++ -target arm64-apple-ios15.0 -isysroot "$sdk" -std=c++17 \
    -DPAINTSPLASH_TARGET_IOS=1 -I"$upstream/runtime/include" \
    "$support/packaging/apple-smoke/AOTLinkProbe.cpp" "$out/fixture-aot.a" \
    -Wl,-map,"$out/fixture-link.map" -Wl,-dead_strip -o "$out/CSOriginalToyAOTLinkCheck"
python3 -B "$support/packaging/check_aot_link_map.py" "$out/fixture-link.map" "$out/fixture-aot.a"
xcrun --sdk iphoneos vtool -show-build "$out/CSOriginalToyAOTLinkCheck"
echo 'Actual Xcode device object, generated table archive and toy static link are complete; no title code or app has been produced.'

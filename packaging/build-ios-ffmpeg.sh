#!/usr/bin/env bash
# Build reviewed public FFmpeg sources for actual iPhoneOS, decoder-only.
# No network or title paths; source archive must be verified independently.
set -euo pipefail
umask 077
die() { printf 'FFmpeg iPhoneOS: %s\n' "$*" >&2; exit 1; }
[[ $# == 3 ]] || die 'usage: build-ios-ffmpeg.sh SUPPORT_ROOT VERIFIED_FFMPEG_9.0.3_SOURCE NEW_PRIVATE_OUTPUT'
[[ "$(uname -s)" == Darwin ]] || die 'requires Mac and genuine iPhoneOS SDK'
support=$(cd "$1" && pwd -P); src=$(cd "$2" && pwd -P); out=$3
[[ -f "$src/configure" && -f "$src/RELEASE" ]] || die 'missing verified FFmpeg source root'
[[ "$(tr -d '\r\n' < "$src/RELEASE")" == 9.0.3 ]] || die 'unexpected FFmpeg source release'
[[ ! -e "$out" && ! -L "$out" ]] || die 'fresh output directory required'
minimum=${CS_IOS_DEPLOYMENT_TARGET:-15.0}
[[ "$minimum" =~ ^[0-9]+\.[0-9]+(\.[0-9]+)?$ ]] || die 'invalid iPhoneOS minimum'
sdk=$(xcrun --sdk iphoneos --show-sdk-path)
clang=$(xcrun --sdk iphoneos --find clang)
ar=$(xcrun --sdk iphoneos --find ar); ranlib=$(xcrun --sdk iphoneos --find ranlib)
nm=$(xcrun --sdk iphoneos --find nm); strip=$(xcrun --sdk iphoneos --find strip)
jobs=${CS_IOS_BUILD_JOBS:-3}; [[ "$jobs" =~ ^[1-9][0-9]?$ ]] || die 'invalid build job count'
mkdir -m 700 "$out"; out=$(cd "$out" && pwd -P)
mkdir -m 700 "$out/build" "$out/install"
# A compiler wrapper avoids unreliable quoting of SDK paths inside configure.
# The toolchain uses Xcode Clang/assembler target platform metadata throughout.
printf '#!/usr/bin/env bash\nexec %q -target %q -isysroot %q "$@"\n' "$clang" "arm64-apple-ios$minimum" "$sdk" > "$out/device-clang"
chmod 700 "$out/device-clang"
cd "$out/build"
# macOS's system Bash 3.2 treats an empty array as unset under nounset.
# Build the always-nonempty configure argv first, then append the optional flag.
configure_args=(--prefix="$out/install" --enable-cross-compile --target-os=darwin --arch=aarch64
  --cc="$out/device-clang" --ld="$out/device-clang" --ar="$ar" --ranlib="$ranlib" --nm="$nm" --strip="$strip"
  --enable-static --disable-shared --enable-pic --disable-autodetect --disable-programs --disable-doc --disable-debug
  --disable-network --disable-avdevice --disable-avfilter --disable-avformat --disable-swscale --disable-swresample
  --disable-everything --enable-decoder=h264,webp,aac --disable-hwaccels --disable-gpl --disable-nonfree)
if [[ "${CS_FFMPEG_DISABLE_ASM:-0}" == 1 ]]; then configure_args+=(--disable-asm); fi
"$src/configure" "${configure_args[@]}"
make -j "$jobs"
make install
for lib in avcodec avutil; do
    python3 -B "$support/Runtime/cmake/check_ios_archive.py" "$out/install/lib/lib$lib.a" --deployment "$minimum"
done
printf 'Actual device FFmpeg archives built; link/decode/IPA still require Xcode and real validation.\n'

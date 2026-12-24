#!/usr/bin/env bash
# Build a device static archive decoder dependency for SDK smoke linkage only.
# This minimal configuration deliberately does not claim all 7z/RAR codecs.
set -euo pipefail
umask 077
die() { printf 'libarchive SDK smoke: %s\n' "$*" >&2; exit 1; }
[[ $# == 2 ]] || die 'usage: build-libarchive-sdk-smoke.sh LOCAL_LIBARCHIVE_SRC NEW_OUTPUT_DIR'
[[ "$(uname -s)" == Darwin ]] || die 'requires macOS and Xcode iPhoneOS SDK'
src=$(cd "$1" && pwd -P)
out=$2
[[ -f "$src/libarchive/archive.h" && -f "$src/libarchive/archive_entry.h" ]] || die 'reviewed source missing'
[[ ! -e "$out" && ! -L "$out" ]] || die 'choose fresh output directory'
mkdir -m 700 "$out"
out=$(cd "$out" && pwd -P)
sdk=$(xcrun --sdk iphoneos --show-sdk-path)
cmake -S "$src" -B "$out/build" -G Xcode \
  -DCMAKE_SYSTEM_NAME=iOS -DCMAKE_OSX_SYSROOT=iphoneos -DCMAKE_OSX_ARCHITECTURES=arm64 \
  -DCMAKE_OSX_DEPLOYMENT_TARGET=15.0 -DCMAKE_FIND_ROOT_PATH="$sdk" \
  -DCMAKE_FIND_ROOT_PATH_MODE_LIBRARY=ONLY -DCMAKE_FIND_ROOT_PATH_MODE_INCLUDE=ONLY \
  -DCMAKE_FIND_ROOT_PATH_MODE_PACKAGE=ONLY -DCMAKE_XCODE_ATTRIBUTE_CODE_SIGNING_ALLOWED=NO \
  -DBUILD_SHARED_LIBS=OFF -DENABLE_TEST=OFF -DENABLE_INSTALL=OFF -DENABLE_TAR=OFF \
  -DENABLE_CPIO=OFF -DENABLE_CAT=OFF -DENABLE_UNZIP=OFF -DENABLE_ZLIB=ON -DENABLE_ICONV=ON \
  -DENABLE_OPENSSL=OFF -DENABLE_MD=OFF -DENABLE_NETTLE=OFF -DENABLE_MBEDTLS=OFF \
  -DENABLE_LIBB2=OFF -DENABLE_LZ4=OFF -DENABLE_LZO=OFF -DENABLE_LZMA=OFF -DENABLE_ZSTD=OFF \
  -DENABLE_BZip2=OFF -DENABLE_LIBXML2=OFF -DENABLE_BSDXML=OFF -DENABLE_EXPAT=OFF \
  -DENABLE_PCREPOSIX=OFF -DENABLE_PCRE2POSIX=OFF -DENABLE_ACL=OFF -DENABLE_XATTR=OFF
cmake --build "$out/build" --config Release --target archive_static
python3 -B - "$out" <<'PY'
import pathlib,sys,shutil
root=pathlib.Path(sys.argv[1])
paths=[p for p in (root/"build").rglob("libarchive.a") if p.is_file()]
if len(paths)!=1: raise SystemExit("expected exactly one built device archive_static library")
dest=root/"libarchive.a"
shutil.copyfile(paths[0],dest)
PY
python3 -B "$(dirname "$0")/../Runtime/cmake/check_ios_archive.py" "$out/libarchive.a" --deployment 15.0
echo 'Device archive decoder smoke dependency built. Codec capability is deliberately not a full player claim.'

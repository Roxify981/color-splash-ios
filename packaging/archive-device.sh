#!/bin/bash
# Archive an existing native iOS game target to private local output only.
set -euo pipefail
umask 077
usage() { echo "usage: $0 PROJECT.xcodeproj|WORKSPACE.xcworkspace SCHEME ExportOptions.plist NEW_OUTPUT_DIR" >&2; }
die() { echo "error: $*" >&2; exit 1; }
[[ $# -eq 4 ]] || { usage; exit 64; }
project=$1; scheme=$2; options=$3; out=$4
[[ -d "$project" && -n "$scheme" && -f "$options" ]] || die "missing project/workspace, scheme, or export options"
case "$project" in
 *.xcodeproj) selector=-project ;;
 *.xcworkspace) selector=-workspace ;;
 *) die "expected an Xcode project or workspace";;
esac
[[ -n "$out" && ! -e "$out" && ! -L "$out" ]] || die "choose a fresh output directory"
[[ "$(uname -s)" = Darwin ]] || die "requires macOS with Xcode and the iOS SDK"
command -v xcodebuild >/dev/null || die "xcodebuild missing; select a full Xcode installation"
xcrun --sdk iphoneos --show-sdk-path >/dev/null || die "iPhoneOS SDK missing"
plist=/usr/libexec/PlistBuddy
method=$("$plist" -c 'Print :method' "$options") || die "missing local device export method"
case "$method" in debugging|development|release-testing|ad-hoc) ;; *) die "requires a local development or registered-device export method";; esac
dest=$("$plist" -c 'Print :destination' "$options" 2>/dev/null || true)
[[ -z "$dest" || "$dest" = export ]] || die "upload destinations are not accepted"
mkdir -p -- "$(dirname -- "$out")"
mkdir -m 700 -- "$out"
out=$(cd -- "$out" && pwd -P)
xcodebuild "$selector" "$project" -scheme "$scheme" -configuration Release \
  -destination 'generic/platform=iOS' -sdk iphoneos \
  -archivePath "$out/Game.xcarchive" -derivedDataPath "$out/DerivedData" \
  -disableAutomaticPackageResolution -skipPackageUpdates LD_GENERATE_MAP_FILE=YES archive
xcodebuild -exportArchive -archivePath "$out/Game.xcarchive" \
  -exportPath "$out/export" -exportOptionsPlist "$options"
shopt -s nullglob
ipas=("$out/export/"*.ipa)
[[ ${#ipas[@]} -eq 1 ]] || die "expected one unthinned exported IPA"
unzip -tqq "${ipas[0]}" || die "invalid IPA container"
printf 'Exported to %s\nInstall on the registered device and verify gameplay before release.\n' "${ipas[0]}"

#!/usr/bin/env bash
# Install only the exact public LunarG macOS SDK core toolchain locally on the
# ephemeral hosted runner. Never fetch title data or use private inputs.
set -euo pipefail
umask 022
[[ $# == 1 && "$(uname -s)" == Darwin ]] || { echo 'Expected a new public Mac shader-tool directory'; exit 64; }
out=$1
[[ ! -e "$out" && ! -L "$out" && -d "$(dirname "$out")" ]] || { echo 'Expected fresh public host tool folder'; exit 1; }
mkdir -m 700 "$out"; out=$(cd "$out" && pwd -P)
version=1.4.335.1
checksum=0d24d7527149eb41947a7093036026b0540a10d28d46162a3e6f652e892aa104
archive="$out/vulkansdk-macos-$version.zip"
base="vulkansdk-macOS-$version"
curl -fL --silent --show-error --retry 2 --max-time 300 -o "$archive" "https://sdk.lunarg.com/sdk/download/$version/mac/vulkan_sdk.zip"
printf '%s  %s\n' "$checksum" "$archive" | shasum -a 256 -c -
mkdir -m 700 "$out/installer"
ditto -x -k "$archive" "$out/installer"
installer="$out/installer/$base.app/Contents/MacOS/$base"
[[ -x "$installer" ]] || { echo 'Expected exact checksummed LunarG installer executable not found'; exit 1; }
# Official unattended core installation. No optional global /usr driver/tool
# installation, iOS SDK components, or third-party package manager upgrades.
# Official copy_only=1 explicitly prohibits copying SDK files to system
# directories and allows installation without sudo/admin credentials.
"$installer" --root "$out/sdk" --accept-licenses --default-answer --confirm-command install com.lunarg.vulkan.core copy_only=1
[[ -d "$out/sdk/macOS/bin" && -x "$out/sdk/macOS/bin/glslc" ]] || { echo 'Verified SDK did not install expected host glslc'; exit 1; }
shaderc="$out/sdk/macOS/bin/glslc"
xcrun lipo -verify_arch "$(uname -m)" "$shaderc"
# Scope the SDK dynamic-library search to this host tool only, not Xcode or
# the eventual device executable. Do not install SDK libraries system-wide.
mkdir -m 700 "$out/tool-bin"
printf '#!/usr/bin/env bash\nexport DYLD_LIBRARY_PATH=%q\nexec %q "$@"\n' "$out/sdk/macOS/lib" "$shaderc" > "$out/tool-bin/glslc"
chmod 700 "$out/tool-bin/glslc"
"$out/tool-bin/glslc" --version
# Public minimal compute shader verifies this exact host compiler runs; it is
# not taken from the game or used as an application shader replacement.
printf '%s\n' '#version 450' 'layout(local_size_x=1) in;' 'void main() {}' > "$out/probe.comp"
"$out/tool-bin/glslc" --target-env=vulkan1.1 -O -c "$out/probe.comp" -o "$out/probe.spv"
python3 -B - "$out/probe.spv" <<'PY'
import pathlib,struct,sys
p=pathlib.Path(sys.argv[1]);b=p.read_bytes();assert len(b)>20 and len(b)%4==0 and struct.unpack_from('<I',b)[0]==0x07230203
print('Verified official public host glslc produced valid SPIR-V header.')
PY
rm -- "$archive" "$out/probe.comp" "$out/probe.spv"
rm -rf -- "$out/installer"
# Subsequent Actions steps use the checked local SDK host binary. No SDK
# driver/library from this installer is copied into the iPhoneOS app bundle.
if [[ -n "${GITHUB_PATH:-}" ]]; then printf '%s\n' "$out/tool-bin" >> "$GITHUB_PATH"; fi

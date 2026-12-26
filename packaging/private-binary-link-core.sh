#!/usr/bin/env bash
# Internal PRIVATE runner process. Parent captures stdout/stderr exclusively to
# private log. Never invoke from an unreviewed/public plaintext artifact path.
set -euo pipefail
umask 077
[[ $# == 7 ]] || exit 64
support=$1; upstream=$2; cipher=$3; work=$4; age=$5; mvk=$6; bundle=$7
[[ -f "$work/input.identity" && -x "$age" && -f "$cipher" ]]
# Keep the entire private-patched source checkout inside the fresh private
# scratch directory. The original reviewed public checkout remains untouched.
cp -R "$upstream" "$work/upstream"
upstream="$work/upstream"
"$age" -d -i "$work/input.identity" "$cipher" | python3 -B "$support/packaging/unpack-private-code-link-input.py" "$work/input"
rm -- "$work/input.identity"
# The decrypted hook bundle is private and exact. Never print its contents,
# diff, symbols, or apply failure to public CI output.
settings="$work/input/native-hooks"; binding="$work/input/binding.json"; archive="$work/input/title.a"
python3 -B "$support/Runtime/PaintSplashIOS/private_link_binding.py" verify --archive "$archive" --binding "$binding" --settings "$settings" --inspect-device-nm >/dev/null
# Old identity is verified above before the surgical single-hook update.
python3 -B "$support/packaging/rebind-r7-settings.py" "$work/input"
unset CS_PRIVATE_R7_SETTINGS_B64
python3 -B "$support/Runtime/PaintSplashIOS/private_link_binding.py" verify --archive "$archive" --binding "$binding" --settings "$settings" --inspect-device-nm >/dev/null
git -C "$upstream" apply --check "$settings/battle-marks-native-settings-and-prompts.patch"
git -C "$upstream" apply "$settings/battle-marks-native-settings-and-prompts.patch"
# Apply reviewed user-facing battle-hint display preference after the authorized native text hooks.
git -C "$upstream" apply --check "$support/Runtime/PaintSplashIOS/0012-ios-battle-hints-preference.patch"
git -C "$upstream" apply "$support/Runtime/PaintSplashIOS/0012-ios-battle-hints-preference.patch"
python3 -B "$support/Runtime/PaintSplashIOS/test_r7_battle_hints.py" "$upstream/runtime/src/battle_marks.cpp"
(cd "$support" && python3 -B Runtime/PaintSplashIOS/test_r7_native_save_status.py "$upstream/runtime/src/hle/fs.cpp")
CS_IOS_BUNDLE_ID="$bundle" CS_IOS_DEPLOYMENT_TARGET=15.0 \
    bash "$support/packaging/configure-private-binary-link.sh" "$support" "$upstream" "$archive" "$mvk" \
    "$support/packaging/CSIOSDeviceDepsFromLocal.cmake" "$settings" "$binding" "$support/packaging/NativeAppInfo.plist" "$work/config"
# Real private device target only, no signing or resources. Keep all generated
# source/link logs private until encrypted result publication.
# CMake configuration feature probes remain real, sequential SDK checks. For
# the subsequent Xcode build only, allow three workers on a sufficiently
# provisioned host, retaining two for smaller/unknown runners.
workers=2
cpu=$(sysctl -n hw.logicalcpu 2>/dev/null || printf '0')
ram=$(sysctl -n hw.memsize 2>/dev/null || printf '0')
if [[ "$cpu" =~ ^[0-9]+$ && "$ram" =~ ^[0-9]+$ ]] && (( cpu >= 4 && ram >= 12884901888 )); then workers=3; fi
printf 'Verified host build worker limit: %s\n' "$workers"
cmake --build "$work/config/project" --config Release --target paintsplash --parallel "$workers"
python3 -B - "$work" <<'PY'
import json,os,pathlib,sys
root=pathlib.Path(sys.argv[1]); project=root/'config/project'
apps=[p for p in project.rglob('paintsplash.app') if p.is_dir() and (p/'Info.plist').is_file()]
maps=[p for p in project.rglob('*') if p.is_file() and 'linkmap' in p.name.lower() and 'arm64' in p.name.lower() and p.suffix=='.txt']
if len(apps)!=1 or len(maps)!=1: raise SystemExit('Expected one actual Release device app and arm64 link map')
(root/'locations.private.txt').write_text(str(apps[0])+'\n'+str(maps[0])+'\n')
# Only reached after the real Release Xcode build exited successfully and a
# unique actual app/link map exists. This is NOT a QA link proof.
marker=root/'xcode-build-succeeded.private.json'
fd=os.open(marker,os.O_WRONLY|os.O_CREAT|os.O_EXCL,0o600)
with os.fdopen(fd,'w') as f:
    json.dump({'schema':'cs-native-build-succeeded-v1','app':str(apps[0].resolve(strict=True)),'link_map':str(maps[0].resolve(strict=True))},f,sort_keys=True);f.write('\n');f.flush();os.fsync(f.fileno())
PY
app=$(sed -n '1p' "$work/locations.private.txt"); linkmap=$(sed -n '2p' "$work/locations.private.txt")
python3 -B "$support/packaging/check-private-binary-link.py" --app "$app" --link-map "$linkmap" \
  --archive "$archive" --settings "$settings" --binding "$binding" \
  --marker "$work/config/project/CS_PRIVATE_BINARY_LINK_ONLY.txt" --bundle-id "$bundle" --minimum 15.0 --output "$work/link-proof.json"

# Require the live link proof to match the newly verified binding. Add this
# receipt only after actual Xcode link and the existing native-site ownership QA.
python3 -B - "$work" <<'PYR7'
import hashlib,json,pathlib,sys,plistlib
w=pathlib.Path(sys.argv[1])
p=w/'link-proof.json'
proof=json.loads(p.read_text())
binding=w/'input'/'binding.json'
b=json.loads(binding.read_text())
h=hashlib.sha256(binding.read_bytes()).hexdigest()
assert h != '635f0bf6c0ebd1b8ad3186d7d128c0daf7c35538294abed115912c51f8d47c9a'
assert b['private_hook_files']['CSNativeSettingsGuest.cpp']=='88cc8e834a1a20d912ce46c5ccb360a98e9f55e492e1d8def57f6eedb166d5f0'
assert proof['binding_sha256']==h
app,mapfile=(w/'locations.private.txt').read_text().splitlines()
app=pathlib.Path(app); binary=(app/'paintsplash').read_bytes()
info=plistlib.loads((app/'Info.plist').read_bytes())
assert info['CFBundleShortVersionString']=='0.1.7' and info['CFBundleVersion']=='7'
assert b'ColorSplash-R7-Diagnostics.txt' in binary or 'ColorSplash-R7-Diagnostics.txt'.encode('utf-16le') in binary
map_bytes=pathlib.Path(mapfile).read_bytes()
assert b'_cs_ios_settings_trace' in map_bytes
assert b'_cs_ios_perf_on_present' in map_bytes and b'_cs_ios_perf_set_active' in map_bytes
proof['r7_diagnostic_callback_linked']=True
proof['r7_build_version']='0.1.7/7'
proof['r7_settings_hook_sha256']=b['private_hook_files']['CSNativeSettingsGuest.cpp']
proof['r5_cold_cache_patch_sha256']='8f34f572becbbae715dacebcb055dab3152a4341c7d91b821cee961004858e4a'
p.write_text(json.dumps(proof,indent=2,sort_keys=True)+'\n')
PYR7

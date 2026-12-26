#!/usr/bin/env bash
# Audited public patch application only. No private hook source enters this stage.
set -euo pipefail
[[ $# == 2 ]] || exit 64
support=$(cd "$1" && pwd -P); upstream=$(cd "$2" && pwd -P)
[[ "$(git -C "$upstream" rev-parse HEAD)" == c0ccf4b74c224f4e2957e64863a008fbdd6612cc ]]
[[ -z "$(git -C "$upstream" status --porcelain --untracked-files=all)" ]]
# Prove the complete pinned public runtime source/include/shader/tool and
# vendored source/license closure is materialized, not merely a sparse HEAD
# with a missing tracked file. No title assets are part of these roots.
python3 -B - "$upstream" <<'PYCODE'
import hashlib,pathlib,stat,subprocess,sys
root=pathlib.Path(sys.argv[1])
roots=('runtime/src','runtime/include','runtime/tools','runtime/shaders','runtime/third_party','cmake','CMakeLists.txt','LICENSE')
manifest=subprocess.check_output(['git','-C',str(root),'ls-tree','-rz','HEAD','--',*roots])
records=manifest.split(b'\0');count=0;total=0;seen=set();vendor=set()
for rec in records:
    if not rec:continue
    box,raw=rec.split(b'\t',1);mode,kind,sha=box.split(b' ');name=raw.decode('utf-8','strict')
    relative=pathlib.PurePosixPath(name)
    if relative.is_absolute() or '..' in relative.parts or name in seen or kind!=b'blob' or mode not in (b'100644',b'100755'):
        raise SystemExit('Unexpected non-source entry in pinned public dependency closure')
    seen.add(name);p=root/name
    try:st=p.lstat()
    except FileNotFoundError:raise SystemExit('Pinned public source path missing from checkout: '+name)
    if p.is_symlink() or not stat.S_ISREG(st.st_mode) or st.st_size>128<<20:
        raise SystemExit('Pinned public source entry is not an ordinary file: '+name)
    h=hashlib.sha1(f'blob {st.st_size}\0'.encode());n=0
    with p.open('rb') as f:
        for b in iter(lambda:f.read(1<<20),b''):h.update(b);n+=len(b)
    if n!=st.st_size or h.hexdigest().encode()!=sha:raise SystemExit('Pinned public source bytes differ: '+name)
    count+=1;total+=n
    if relative.parts[:2]==('runtime','third_party') and len(relative.parts)>=4:vendor.add(relative.parts[2])
required={'runtime/third_party/paintsplash_vk/bc_decoder_choice.h','runtime/third_party/paintsplash_vk/bc_reference.h','runtime/third_party/paintsplash_vk/sampler_filtering.h','CMakeLists.txt','LICENSE'}
expected_vendor={'cemu','fmt','lzma920','zstd','paintsplash_vk','mesa-turnip'}
if not required<=seen or vendor!=expected_vendor or count!=585 or total!=7546330:raise SystemExit('Pinned public source/dependency closure is incomplete')
print(f'Verified exact public pinned runtime source and six vendored source/license trees: {count} files, {total} bytes.')
PYCODE
python3 -B "$support/TitleAOT/patch_pinned.py" "$upstream"
for rel in Patches/0001-ios-input-prompt-source.patch Patches/0002-ios-optional-mic-level.patch \
  PaintSplashDisplay/iOS/0001-ios-native-window.patch \
  PaintSplashDisplay/iOS/0002-ios-render-budget-telemetry.patch \
  PaintSplashDisplay/iOS/0003-ios-framegen-allocation-fallback.patch \
  Runtime/PaintSplashIOS/0001-ios-platform-aot-bootstrap.patch \
  Runtime/Mods/0001-ios-content-only-mount.patch \
  Runtime/PaintSplashIOS/0002-ios-native-save-durability.patch \
  Runtime/PaintSplashIOS/0004-ios-save-quota-checkpoint.patch \
  Runtime/PaintSplashIOS/0004-ios-hardware-battle-controls.patch \
  Patches/0004-ios-controller-round-font-fallback.patch \
  Runtime/PaintSplashIOS/0005-ios-cold-cache-budget.patch \
  Runtime/PaintSplashIOS/0006-ios-host-present-timing.patch \
  Runtime/PaintSplashIOS/0007-ios-title-gamepad-recovery.patch \
  Runtime/PaintSplashIOS/0008-ios-vma-memory-telemetry.patch \
  Runtime/PaintSplashIOS/0009-ios-battle-keyboard-focus.patch \
  Runtime/PaintSplashIOS/0010-ios-bounded-cache-warmup.patch \
  Runtime/PaintSplashIOS/0011-ios-compile-stall-telemetry.patch \
  Runtime/PaintSplashIOS/0013-ios-native-save-diagnostics.patch; do
  test -f "$support/$rel"; git -C "$upstream" apply --check "$support/$rel"; git -C "$upstream" apply "$support/$rel"
done
git -C "$upstream" diff --check
# Do not apply separate 0003 PUA patch: matching private merged native Settings/
# tutorial/keyboard/controller patch is verified and applied only after decrypt.

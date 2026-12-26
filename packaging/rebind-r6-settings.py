#!/usr/bin/env python3
"""Apply one reviewed private settings adapter to the exact previously verified binding.

Only called after the original private archive/hook identity has passed normal
verification on the authorized runner. Preserve every original title, archive,
site, and coverage field; verify the replacement input by exact SHA and run the
normal binding verifier again before configuring the native app.
"""
import base64, hashlib, json, os, pathlib, sys

OLD_BINDING = "635f0bf6c0ebd1b8ad3186d7d128c0daf7c35538294abed115912c51f8d47c9a"
ARCHIVE = "83378d21428f856e15407a77f00f9d8e977c9bf100ab899c95a38c8969a38cb3"
NEW_HOOK = "565d40885f4225009254fad7facb39c5f053bd0448058829c72141d37754d634"
NAME = "CSNativeSettingsGuest.cpp"

def digest(data):
    return hashlib.sha256(data).hexdigest()

def change_binding(raw, source, old_hook):
    if digest(raw) != OLD_BINDING or digest(source) != NEW_HOOK:
        raise ValueError("Unexpected original binding or reviewed adapter.")
    old=json.loads(raw)
    if old["archive_sha256"] != ARCHIVE or old["private_hook_files"][NAME] != digest(old_hook):
        raise ValueError("Unexpected archive or original adapter.")
    new=json.loads(raw)
    new["private_hook_files"][NAME]=NEW_HOOK
    expected=json.loads(raw)
    expected["private_hook_files"][NAME]=NEW_HOOK
    if new != expected: raise ValueError("Unexpected identity change.")
    return (json.dumps(new,indent=2,sort_keys=True)+"\n").encode()

def main():
    directory=pathlib.Path(sys.argv[1])
    bound=directory/"binding.json"
    hook=directory/"native-hooks"/NAME
    if not bound.is_file() or bound.is_symlink() or not hook.is_file() or hook.is_symlink():
        raise ValueError("Missing regular private input.")
    source=base64.b64decode(os.environ.pop("CS_PRIVATE_R6_SETTINGS_B64"),validate=True)
    raw=bound.read_bytes()
    revised=change_binding(raw,source,hook.read_bytes())
    old=json.loads(raw); new=json.loads(revised)
    if {k:v for k,v in old.items() if k!="private_hook_files"} != {k:v for k,v in new.items() if k!="private_hook_files"}:
        raise ValueError("Unexpected archive/title/coverage change.")
    if {k:v for k,v in old["private_hook_files"].items() if k!=NAME} != {k:v for k,v in new["private_hook_files"].items() if k!=NAME}:
        raise ValueError("Unexpected other hook change.")
    hook.write_bytes(source)
    bound.write_bytes(revised)
    print("Verified single reviewed settings-adapter replacement; prior AOT binding fields preserved.")

if __name__=="__main__":
    try: main()
    except Exception:
        sys.exit("Private R6 settings adapter update failed.")

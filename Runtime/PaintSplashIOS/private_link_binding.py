#!/usr/bin/env python3
"""Original local build-input identity binder for a private device binary link.

Create only on the authorized private title workspace after verified AOT.
Verification on another **authorized private** Apple environment accepts the
exact locally constructed archive and private hook source set. This is not a
signature, remote transfer, publication authorization, title-data substitute,
or IPA packager. Never run a title-bearing link job in a public repository.
"""
from __future__ import annotations
import argparse
import hashlib
import json
import os
from pathlib import Path
import re
import subprocess
import sys

SCHEMA = "cs-private-binary-link-v1"
HEX = re.compile(r"[0-9a-f]{64}\Z")
SITE = re.compile(r"(?:0x)?([0-9A-Fa-f]{8})\Z")
FILES = (
    "CSNativeSettingsGuest.cpp", "CSNativeSettingsGuest.hpp",
    "CSNativeSettingsDialog.h", "CSNativeSettingsDialogModel.hpp",
    "hooks_cs_ios_native_settings.txt", "native_settings_site_receipt.json",
    "CSNativeTutorialGuest.cpp", "CSNativeTutorialGuest.hpp",
    "hooks_cs_ios_tutorial_prompts.txt", "tutorial_site_receipt.json",
    "battle-marks-native-settings-and-prompts.patch",
)

def check(cond, reason):
    if not cond:
        raise ValueError(reason)

def regular(p: Path):
    check(p.is_file() and not p.is_symlink(), "missing or linked build input")
    return p

def digest(p: Path):
    h = hashlib.sha256()
    with regular(p).open("rb") as f:
        for chunk in iter(lambda: f.read(1024 * 1024), b""):
            h.update(chunk)
    return h.hexdigest()

def small_json(p: Path):
    regular(p)
    check(p.stat().st_size <= 256 * 1024, "oversize identity receipt")
    return json.loads(p.read_text(encoding="utf-8"))

def metadata(manifest: Path):
    regular(manifest)
    with manifest.open("rt", encoding="utf-8") as f:
        check(f.readline().strip() == "CS_AOT_V1", "unexpected AOT manifest schema")
        rows = {}
        for key in ("target", "rpx", "entry", "patch"):
            fields = f.readline().strip().split()
            check(len(fields) == 2 and fields[0] == key, "invalid AOT manifest metadata")
            rows[key] = fields[1]
    check(re.fullmatch(r"arm64-apple-ios[0-9]+\.[0-9]+(?:\.[0-9]+)?", rows["target"]) and HEX.fullmatch(rows["rpx"]) and HEX.fullmatch(rows["patch"]) and re.fullmatch(r"[0-9A-Fa-f]{8}", rows["entry"]), "invalid device/title AOT identity")
    return rows

def coverage(manifest: Path, summary: dict):
    counts = {"functions": 0, "imports": 0, "modules": 0, "function_imports": 0, "data_imports": 0}
    with regular(manifest).open("rt", encoding="utf-8") as f:
        for line in f:
            parts = line.split()
            if not parts: continue
            if parts[0] == "function": counts["functions"] += 1
            elif parts[0] == "object": counts["modules"] += 1
            elif parts[0] == "import":
                check(len(parts) == 7 and parts[3] in ("0", "1"), "invalid import manifest row")
                counts["imports"] += 1
                counts["function_imports" if parts[3] == "1" else "data_imports"] += 1
    for field in ("functions", "imports", "modules"):
        check(counts[field] == summary.get(field) and counts[field] > 0, "AOT aggregate summary differs from exact manifest")
    sites = summary.get("site_reference_count")
    check(type(sites) is int and sites >= 6 and summary.get("unhandled") == 0, "AOT hook coverage/instruction preflight failed")
    counts.update(site_reference_count=sites, unhandled=0)
    return counts

def hook_set(settings: Path, rpx: str):
    check(settings.is_dir() and not settings.is_symlink(), "missing real private hook directory")
    hashes = {name: digest(settings / name) for name in FILES}
    sites = []
    for name, count in (("native_settings_site_receipt.json", 4), ("tutorial_site_receipt.json", 2)):
        receipt = small_json(settings / name)
        check(receipt.get("rpx_sha256") == rpx and isinstance(receipt.get("sites"), list) and len(receipt["sites"]) == count, "hook receipt/title mismatch")
        for row in receipt["sites"]:
            m = SITE.fullmatch(row["address"])
            check(m is not None, "invalid native site receipt")
            sites.append("site_" + m.group(1).upper())
    check(len(set(sites)) == len(sites), "duplicate native sites")
    return hashes, sorted(sites)

def create(args):
    m = metadata(args.manifest)
    rpx = digest(args.game_root / "code/main.rpx")
    check(rpx == m["rpx"] and (args.game_root / "content").is_dir() and (args.game_root / "meta").is_dir(), "AOT does not bind complete verified local title")
    sha = digest(args.manifest)
    qa = small_json(args.aot_summary)
    check(qa.get("manifest_sha256") == sha and qa.get("unhandled") == 0 and qa.get("site_reference_count", 0) >= 6 and qa.get("modules", 0) > 0 and qa.get("functions", 0) > 0, "AOT summary is incomplete or not this exact manifest")
    counts = coverage(args.manifest, qa)
    hooks, sites = hook_set(args.settings, rpx)
    receipt = dict(schema=SCHEMA, target=m["target"], rpx_sha256=rpx, entry=m["entry"], patch_sha256=m["patch"],
                   archive_sha256=digest(args.archive), manifest_sha256=sha,
                   aot_summary_sha256=digest(args.aot_summary), coverage=counts, private_hook_files=hooks, expected_native_sites=sites,
                   stage="binary-link-only-not-an-ipa")
    fd = os.open(args.output, os.O_WRONLY | os.O_CREAT | os.O_EXCL, 0o600)
    with os.fdopen(fd, "w", encoding="utf-8") as out:
        json.dump(receipt, out, indent=2, sort_keys=True)
        out.write("\n"); out.flush(); os.fsync(out.fileno())

def verify(args):
    r = small_json(args.binding)
    check(r.get("schema") == SCHEMA and r.get("stage") == "binary-link-only-not-an-ipa", "invalid private binary-link binding")
    for key in ("archive_sha256", "rpx_sha256", "manifest_sha256", "aot_summary_sha256", "patch_sha256"):
        check(isinstance(r.get(key), str) and HEX.fullmatch(r[key]), "invalid build identity digest")
    check(isinstance(r.get("target"), str) and re.fullmatch(r"arm64-apple-ios[0-9]+\.[0-9]+(?:\.[0-9]+)?", r["target"]), "invalid device target")
    counts = r.get("coverage")
    expected_counts = {"functions", "imports", "modules", "function_imports", "data_imports", "site_reference_count", "unhandled"}
    check(isinstance(counts, dict) and set(counts) == expected_counts and all(type(n) is int and n >= 0 for n in counts.values()), "missing aggregate native AOT coverage")
    check(counts["functions"] > 0 and counts["modules"] > 0 and counts["imports"] == counts["function_imports"] + counts["data_imports"] and counts["site_reference_count"] >= 6 and counts["unhandled"] == 0, "invalid aggregate device coverage")
    check(digest(args.archive) == r["archive_sha256"], "device archive differs from verified private binding")
    hooks, sites = hook_set(args.settings, r["rpx_sha256"])
    check(hooks == r.get("private_hook_files") and sites == r.get("expected_native_sites"), "native hook bundle differs from verified private binding")
    if args.inspect_device_nm:
        # Apple tool output can contain unrelated non-UTF8 bytes. Required
        # site names are exact ASCII, so compare byte tokens without decoding.
        proc = subprocess.run(["xcrun", "--sdk", "iphoneos", "nm", "-u", str(args.archive)], capture_output=True, check=False)
        check(proc.returncode == 0, "could not inspect actual device archive native-site references")
        check(all(re.search(rb"(?<![A-Za-z0-9_])_" + re.escape(site.encode("ascii")) + rb"(?![A-Za-z0-9_])", proc.stdout) for site in sites),
              "device archive lacks required native title site reference")
    # Captured by private CMake (not printed in build logs).
    print(r["rpx_sha256"])

def main():
    p = argparse.ArgumentParser()
    sub = p.add_subparsers(dest="command", required=True)
    c = sub.add_parser("create")
    for arg in ("archive", "manifest", "aot-summary", "game-root", "settings", "output"):
        c.add_argument("--" + arg, type=Path, required=True)
    v = sub.add_parser("verify")
    for arg in ("archive", "settings", "binding"):
        v.add_argument("--" + arg, type=Path, required=True)
    v.add_argument("--inspect-device-nm", action="store_true")
    args = p.parse_args()
    try:
        create(args) if args.command == "create" else verify(args)
    except (OSError, ValueError, TypeError, KeyError, AttributeError, json.JSONDecodeError):
        # Do not emit private paths, asset names or title symbols into build logs.
        print("Private device link identity verification failed.", file=sys.stderr)
        return 1
    return 0

if __name__ == "__main__":
    raise SystemExit(main())

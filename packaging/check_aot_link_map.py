#!/usr/bin/env python3
"""Require live static table definitions from the expected generated archive in an Apple link map."""
import argparse
import pathlib
import re
import sys

TABLES = {
    "_g_recomp_funcs", "_g_recomp_func_count", "_g_recomp_imports",
    "_g_recomp_import_count", "_g_recomp_entry_point",
}
OBJ = re.compile(r'^\[\s*(\d+)\]\s+(.+)$')
SYMBOL = re.compile(r'^0x[0-9A-Fa-f]+\s+0x[0-9A-Fa-f]+\s+\[\s*(\d+)\]\s+(\S+)\s*$')

def check(path, archive):
    objects={}
    live={name:[] for name in TABLES}
    section=None
    arch=None
    with path.open(encoding="utf-8",errors="strict") as f:
        for line in f:
            line=line.strip()
            if line.startswith("# Arch:"): arch=line.split(":",1)[1].strip()
            if line.startswith("# Object files:"): section="objects";continue
            if line.startswith("# Symbols:"): section="symbols";continue
            if line.startswith("# Dead Stripped Symbols:"): section="dead";continue
            if line.startswith("# Sections:"): section="sections";continue
            if line.startswith("#"): continue
            if section=="objects":
                match=OBJ.match(line)
                if match: objects[int(match.group(1))]=match.group(2)
            elif section=="symbols":
                match=SYMBOL.match(line)
                if match and match.group(2) in TABLES:
                    live[match.group(2)].append(int(match.group(1)))
    if arch!="arm64": raise ValueError("link map not for arm64")
    archive=str(archive.resolve())
    for name, indices in sorted(live.items()):
        if len(indices)!=1: raise ValueError(f"expected exactly one live {name}")
        provenance=objects.get(indices[0],"")
        if not provenance.startswith(archive+"("):
            raise ValueError(f"{name} did not link from the expected generated archive")
    return len(live)

if __name__=="__main__":
    parser=argparse.ArgumentParser(description=__doc__)
    parser.add_argument("map",type=pathlib.Path)
    parser.add_argument("archive",type=pathlib.Path)
    args=parser.parse_args()
    try: print(f"Live AOT table definitions verified: {check(args.map,args.archive)}")
    except (OSError,ValueError) as e: sys.exit(f"Native link-map check failed: {e}")

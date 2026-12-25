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
OBJ = re.compile(r'^\[\s*(\d+)\]\s+(.+)$', re.ASCII)
SYMBOL = re.compile(r'^0x[0-9A-Fa-f]+\s+0x[0-9A-Fa-f]+\s+\[\s*(\d+)\]\s+(\S+)\s*$', re.ASCII)

def archive_member_matches(provenance, archive):
    # Normalize the exact archive pathname, not the whole archive(member)
    # string. Darwin's /var and /private/var (or a temporary symlink) identify
    # the same file. A similarly named archive, a path prefix, or an absent
    # member never qualifies as provenance.
    if not provenance.endswith(')') or '(' not in provenance:
        return False
    candidate, member = provenance[:-1].rsplit('(', 1)
    if not candidate or not pathlib.Path(candidate).is_absolute() or not member or '/' in member or '\\' in member or member in ('.', '..'):
        return False
    try:
        return pathlib.Path(candidate).resolve(strict=True) == archive
    except (OSError, RuntimeError):
        return False

def check(path, archive):
    objects={}
    live={name:[] for name in TABLES}
    section=None
    arch=None
    with path.open(encoding="utf-8",errors="surrogateescape",newline="") as f:
        for line in f:
            line=line.strip(' \t\r\n')
            if line.startswith("# Arch:"):
                if arch is not None: raise ValueError("duplicate link map architecture")
                arch=line.split(":",1)[1].strip(" \t\r\n")
            if line.startswith("# Object files:"): section="objects";continue
            if line.startswith("# Symbols:"): section="symbols";continue
            if line.startswith("# Dead Stripped Symbols:"): section="dead";continue
            if line.startswith("# Sections:"): section="sections";continue
            if line.startswith("#"): continue
            if section=="objects":
                match=OBJ.match(line)
                if match:
                    index=int(match.group(1))
                    if index in objects: raise ValueError("duplicate link map object index")
                    objects[index]=match.group(2)
            elif section=="symbols":
                match=SYMBOL.match(line)
                if match and match.group(2) in TABLES:
                    live[match.group(2)].append(int(match.group(1)))
    if arch!="arm64": raise ValueError("link map not for arm64")
    archive=archive.resolve(strict=True)
    if not archive.is_file(): raise ValueError("expected generated archive is not a file")
    for name, indices in sorted(live.items()):
        if len(indices)!=1: raise ValueError(f"expected exactly one live {name}")
        provenance=objects.get(indices[0],"")
        if not archive_member_matches(provenance, archive):
            raise ValueError(f"{name} did not link from the expected generated archive")
    return len(live)

if __name__=="__main__":
    parser=argparse.ArgumentParser(description=__doc__)
    parser.add_argument("map",type=pathlib.Path)
    parser.add_argument("archive",type=pathlib.Path)
    args=parser.parse_args()
    try: print(f"Live AOT table definitions verified: {check(args.map,args.archive)}")
    except (OSError,ValueError) as e: sys.exit(f"Native link-map check failed: {e}")

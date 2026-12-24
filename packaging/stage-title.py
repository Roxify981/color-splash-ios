#!/usr/bin/env python3
"""Build-machine utility only: stage one extracted title from a privately supplied ZIP."""
import argparse
from pathlib import Path, PurePosixPath
import os
import shutil
import stat
import tempfile
import zipfile

ROOTS = {"code", "content", "meta"}


def stage(source, destination, max_bytes=None, reserve_bytes=0):
    if reserve_bytes < 0:
        raise ValueError("build storage reserve must be nonnegative")
    if max_bytes is not None and max_bytes <= 0:
        raise ValueError("output size limit must be positive")
    if destination.exists() or destination.is_symlink():
        raise ValueError("choose a NEW private staging directory, not an existing path")
    folder = destination.parent.resolve(strict=True)
    with zipfile.ZipFile(source) as zf:
        records, seen, total = [], set(), 0
        for info in zf.infolist():
            if info.is_dir(): continue
            if info.flag_bits & 1:
                raise ValueError("requires a normal ZIP of an already-extracted title, without encryption")
            name = info.filename
            norm = PurePosixPath(name)
            if not norm.parts or norm.is_absolute() or any(c in name for c in ("\\",":","\0")) or ".." in norm.parts:
                raise ValueError("expected ordinary relative paths inside the title ZIP")
            if stat.S_IFMT(info.external_attr >> 16) not in (0,stat.S_IFREG):
                raise ValueError("expected regular input files")
            if norm.parts[0] == "__MACOSX" or any(p.startswith(".") for p in norm.parts):
                continue
            records.append((norm,info))
        prefixes=[p.parts[:-2] for p,_ in records if p.parts[-2:] == ("code","main.rpx")]
        if len(prefixes)!=1:
            raise ValueError("expected exactly one extracted code/main.rpx; a ZIP of a WUA/disc image is not an extracted title")
        prefix=prefixes[0]
        files=[]
        for p,info in records:
            if p.parts[:len(prefix)]!=prefix: continue
            rel=p.parts[len(prefix):]
            if len(rel)<2 or rel[0] not in ROOTS: continue
            canon="/".join(rel).casefold()
            if canon in seen: raise ValueError("duplicate file name within the staged title")
            seen.add(canon)
            total+=info.file_size
            if max_bytes is not None and total > max_bytes: raise ValueError("staged title exceeds configured size limit")
            files.append((rel,info))
        if "meta/meta.xml" not in seen or not any(path.startswith("content/") for path in seen):
            raise ValueError("expected code/main.rpx, meta/meta.xml, and nonempty content/")
        free=shutil.disk_usage(folder).free
        if total+reserve_bytes>free:
            raise OSError(f"not enough free space: {total:,} staged bytes + {reserve_bytes:,} build reserve; {free:,} available")
        with tempfile.TemporaryDirectory(dir=folder, prefix=".stage-title-") as tmp:
            prepared=Path(tmp)/"title"
            prepared.mkdir(mode=0o700)
            for rel,info in files:
                out=prepared.joinpath(*rel)
                out.parent.mkdir(parents=True,exist_ok=True)
                with zf.open(info) as fin,out.open("xb") as fout:
                    shutil.copyfileobj(fin,fout,length=1<<20)
            if destination.exists() or destination.is_symlink(): raise FileExistsError("destination was created during staging")
            prepared.rename(destination)
    return len(files), total


if __name__ == "__main__":
    ap=argparse.ArgumentParser(description=__doc__)
    ap.add_argument("zip",type=Path); ap.add_argument("new_output_directory",type=Path)
    ap.add_argument("--max-gib",type=int,help="optional local staging-space budget; default uses available disk capacity")
    reserve=ap.add_mutually_exclusive_group()
    reserve.add_argument("--reserve-gib",type=int,default=0,help="free GiB reserved after extraction for native generation, build and archives")
    reserve.add_argument("--reserve-bytes",type=int,help="exact post-stage free-byte reserve")
    a=ap.parse_args()
    os.umask(0o077)
    try:
        budget=a.reserve_bytes if a.reserve_bytes is not None else a.reserve_gib*(1<<30)
        n,size=stage(a.zip,a.new_output_directory,None if a.max_gib is None else a.max_gib*(1<<30),reserve_bytes=budget)
    except (OSError, ValueError, NotImplementedError, RuntimeError, zipfile.BadZipFile) as exc:
        ap.exit(1,f"Could not stage the title: {exc}\n")
    print(f"Privately staged {n} build inputs ({size:,} bytes). This is not a compatibility/build result.")

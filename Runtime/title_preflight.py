#!/usr/bin/env python3
"""Offline metadata match, not a game build, decryption tool, or completeness proof."""
import argparse
import hashlib
import json
from pathlib import Path
import xml.etree.ElementTree as ET

SOURCE = 'https://github.com/SomeComputerGuy/paintsplash#game-files'
US_JP = '0b6993a5b83e9e0a844c0fea549503ebf728399f64406cae17fd4cff27e219dc'
EU = '6c6369eaf984994ac64cde79b4244a4622bab5dc153e0e07a4fe5f5d60d7f7b2'
PROFILES = {'000500001f600a00': ('USA',16,US_JP), '000500001f600900': ('Japan',16,US_JP), '000500001f600b00': ('Europe',0,EU)}


def match(tid, version, digest):
    profile = PROFILES.get(tid.lower())
    if not profile: return {'status':'unsupported_title_id'}
    region, expected_version, expected_digest = profile
    if version != expected_version: return {'status':'unverified_revision','region':region,'version':version}
    if digest != expected_digest: return {'status':'unmatched_executable','region':region}
    return {'status':'known_executable_and_title_metadata','region':region,'version':version}


def inspect(path):
    if path.is_file() and path.suffix.lower() == '.wua': return {'status':'archive_not_inspected','next':'Use a trusted archive reader on the already-decrypted WUA to provide code/main.rpx, content, and meta/meta.xml.'}
    exe, data, meta = path/'code/main.rpx', path/'content', path/'meta/meta.xml'
    missing = [n for n, ok in [('code/main.rpx',exe.is_file()),('content/',data.is_dir()),('meta/meta.xml',meta.is_file())] if not ok]
    if missing: return {'status':'missing_inputs','missing':missing}
    if not any(item.is_file() for item in data.rglob('*')): return {'status':'empty_content'}
    if meta.stat().st_size > 2**20: return {'status':'unsupported_metadata_size'}
    root = ET.fromstring(meta.read_bytes()); tid = (root.findtext('title_id') or '').strip(); v = (root.findtext('title_version') or '').strip()
    if not v.isascii() or not v.isdecimal(): return {'status':'invalid_metadata_version'}
    h = hashlib.sha256()
    with exe.open('rb') as f:
        for b in iter(lambda:f.read(1024*1024),b''): h.update(b)
    return match(tid, int(v, 10), h.hexdigest())


if __name__ == '__main__':
    p=argparse.ArgumentParser(description=__doc__); p.add_argument('dump',type=Path)
    try: result=inspect(p.parse_args().dump)
    except (OSError,ET.ParseError,ValueError) as e: result={'status':'unreadable_or_invalid_input','reason':type(e).__name__}
    print(json.dumps(result,sort_keys=True))
    raise SystemExit(0 if result['status']=='known_executable_and_title_metadata' else 1)

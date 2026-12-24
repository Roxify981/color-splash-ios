#!/usr/bin/env python3
"""Check public helper IR metadata, not proprietary generated title objects."""
import pathlib,re,sys

def verify(text: str) -> None:
    if not re.search(r'^target triple\s*=\s*"(?:arm64|aarch64)-apple-ios15\.0(?:\.0)?"\s*$',text,re.M):
        raise ValueError('expected exact baseline iPhoneOS device 15.0 target triple')
    if not re.search(r'^@g_ppc_mem_base\s*=\s*external\b[^\n]*\bglobal\s+ptr\b',text,re.M):
        raise ValueError('expected dynamic external guest memory base declaration')
    if not (re.search(r'\bcall\s+preserve_mostcc\s+i32\s+@ppc_entry\(',text) and
            re.search(r'^declare\s+preserve_mostcc\s+i32\s+@ppc_entry\(',text,re.M)):
        raise ValueError('expected original preserve_most calling convention in helper IR')
    if re.search(r'\b(?:LLVMOrcCreateLLJIT|dlopen|mprotect)\b',text):
        raise ValueError('unexpected runtime executable-code loading reference')

if __name__=='__main__':
    if len(sys.argv)!=2: raise SystemExit('usage: check-public-ios-ops.py DISASSEMBLED_PUBLIC_IR_FILE')
    try:
        p=pathlib.Path(sys.argv[1]); verify(p.read_text()); print('Verified public iOS helper target/guest-memory/calling convention.')
    except (OSError,UnicodeError,ValueError) as e: raise SystemExit(str(e))

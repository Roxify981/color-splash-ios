#!/usr/bin/env python3
"""Only synthetic IR, generated offline. Emits target relocatable object files, no JIT."""
import argparse
import ctypes as C
import ctypes.util
from pathlib import Path
import struct

ARG = argparse.ArgumentParser()
ARG.add_argument("output", type=Path)
ARG.add_argument("--lib", default=ctypes.util.find_library("LLVM-19"))
args = ARG.parse_args()
if not args.lib:
    ARG.error("please supply a host LLVM library with AArch64 and X86 C-API targets")
llvm = C.CDLL(args.lib)
P, S, I, Z = C.c_void_p, C.c_char_p, C.c_int, C.c_size_t
PP = C.POINTER(P)
def api(name, result, *params):
    f = getattr(llvm, name)
    f.restype, f.argtypes = result, list(params)
    return f
context = api("LLVMContextCreate", P)
ctx_free = api("LLVMContextDispose", None, P)
buffer_create = api("LLVMCreateMemoryBufferWithMemoryRangeCopy", P, S,Z,S)
buffer_data = api("LLVMGetBufferStart", P,P)
buffer_size = api("LLVMGetBufferSize", Z,P)
buffer_free = api("LLVMDisposeMemoryBuffer", None,P)
parse = api("LLVMParseIRInContext", I,P,P,PP,PP)
verify = api("LLVMVerifyModule", I,P,I,PP)
dispose_module = api("LLVMDisposeModule", None,P)
dispose_message = api("LLVMDisposeMessage", None,P)
get_target = api("LLVMGetTargetFromTriple", I,S,PP,PP)
machine = api("LLVMCreateTargetMachine", P,P,S,S,S,I,I,I)
machine_free = api("LLVMDisposeTargetMachine", None,P)
data_layout = api("LLVMCreateTargetDataLayout", P,P)
layout_string = api("LLVMCopyStringRepOfTargetData", P,P)
layout_free = api("LLVMDisposeTargetData", None,P)
set_target = api("LLVMSetTarget", None,P,S)
set_layout = api("LLVMSetDataLayout", None,P,S)
emit = api("LLVMTargetMachineEmitToMemoryBuffer", I,P,P,I,PP,PP)

def checked(status, err):
    if status:
        detail = C.string_at(err).decode(errors="replace") if err.value else "LLVM error"
        if err.value: dispose_message(err)
        raise RuntimeError(detail)
    if err.value: dispose_message(err)
    err.value = None

# Entirely original guest-like toy functions; *not* game code.
GUEST = b"""
%State = type { i32, i32 }
declare void @fake_hle(ptr)
define void @guest_a(ptr %p) {
entry:
  %x = load i32, ptr %p
  %v = add i32 %x, 2
  store i32 %v, ptr %p
  ret void
}
define void @guest_b(ptr %p) {
entry:
  call void @guest_a(ptr %p)
  call void @fake_hle(ptr %p)
  ret void
}
"""
TABLE = b"""
%Entry = type { i32, ptr }
declare void @guest_a(ptr)
declare void @guest_b(ptr)
@cs_fake_entry_count = constant i32 2
@cs_fake_entries = constant [2 x %Entry] [%Entry { i32 4096, ptr @guest_a }, %Entry { i32 8192, ptr @guest_b }]
"""
def object_bytes(ir, triple, arch):
    for suffix in ("TargetInfo","Target","TargetMC","AsmPrinter"):
        api("LLVMInitialize"+arch+suffix, None)()
    c = context()
    module, err, target, out = P(), P(), P(), P()
    tm = None
    try:
        # Parse consumes the input memory buffer.
        checked(parse(c,buffer_create(ir,len(ir),b"synthetic"),C.byref(module),C.byref(err)),err)
        checked(get_target(triple,C.byref(target),C.byref(err)),err)
        tm = machine(target, triple, b"generic", b"", 2, 2, 0)
        if not tm: raise RuntimeError("LLVM target machine unavailable")
        layout = data_layout(tm)
        rep = layout_string(layout)
        set_target(module,triple)
        set_layout(module,C.string_at(rep))
        dispose_message(rep); layout_free(layout)
        checked(verify(module, 2, C.byref(err)),err)
        # LLVMObjectFile=1, target machine produces relocatable native code.
        checked(emit(tm,module,1,C.byref(err),C.byref(out)),err)
        return C.string_at(buffer_data(out), buffer_size(out))
    finally:
        if out.value: buffer_free(out)
        if tm: machine_free(tm)
        if module.value: dispose_module(module)
        ctx_free(c)

def macho_check(data, expected):
    magic,cpu,subtype,filetype,ncmds,size,flags,reserved = struct.unpack_from("<8I", data)
    assert magic == 0xfeedfacf and cpu == 0x100000c and filetype == 1
    ios = False; symtab = None; pos = 32
    for _ in range(ncmds):
        cmd,length = struct.unpack_from("<2I",data,pos)
        assert length >= 8 and pos+length <= len(data)
        if cmd == 0x32: # LC_BUILD_VERSION
            ios = struct.unpack_from("<I",data,pos+8)[0] == 2
        if cmd == 0x25: # LC_VERSION_MIN_IPHONEOS
            ios = True
        if cmd == 2: # LC_SYMTAB
            symtab = struct.unpack_from("<4I",data,pos+8)
        pos += length
    assert ios and symtab
    symoff,nsyms,stroff,strsize = symtab
    assert stroff+strsize <= len(data) and symoff+nsyms*16 <= len(data)
    names = set()
    for i in range(nsyms):
        off,*_ = struct.unpack_from("<IBBHQ",data,symoff+i*16)
        if off < strsize:
            names.add(data[stroff+off:data.index(b"\0",stroff+off,stroff+strsize)].decode())
    assert set(expected) <= names, (expected,names)
    assert not names.intersection({"_dlopen","_mmap","_mprotect","_LLVMOrcCreateLLJIT"})
    return names

args.output.mkdir(parents=True, exist_ok=True)
for stem,ir,symbols in (
    ("synthetic_functions",GUEST,("_guest_a","_guest_b","_fake_hle")),
    ("synthetic_dispatch",TABLE,("_cs_fake_entries","_cs_fake_entry_count","_guest_a","_guest_b"))):
    ios = object_bytes(ir,b"arm64-apple-ios15.0","AArch64")
    macho_check(ios,symbols)
    (args.output/(stem+".ios.o")).write_bytes(ios)
    host = object_bytes(ir,b"x86_64-unknown-linux-gnu","X86")
    assert host[:4] == b"\x7fELF"
    (args.output/(stem+".host.o")).write_bytes(host)
print("PASS: LLVM produced both arm64-apple-ios15.0 Mach-O object files, with iOS load command and expected table/guest/HLE symbols.")

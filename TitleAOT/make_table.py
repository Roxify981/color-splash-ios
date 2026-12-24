#!/usr/bin/env python3
"""Validate offline iPhoneOS objects + analyzed manifest; emit static table source.
No game data is downloaded, read by this helper, or executed. Generated code stays private."""
import argparse,collections,hashlib,pathlib,re,struct,sys
SHA=re.compile(r"[0-9a-f]{64}\Z")
ADDR=re.compile(r"[0-9A-F]{8}\Z")
FN=re.compile(r"f_E?[0-9A-F]{8}\Z")
IMP=re.compile(r"imp_[A-Za-z0-9_]+\Z")
OBJ=re.compile(r"m_[0-9a-f]{40}_([0-9a-f]{16})\.o\Z")
def check(cond,msg):
    if not cond:raise ValueError(msg)
def identity(h):
    check(len(h)>0 and len(h)<=1024 and len(h)%2==0 and bool(re.fullmatch("[0-9a-f]+",h)), "invalid import identity")
    b=bytes.fromhex(h);check(b"\0" not in b,"NUL import identity")
    return b
def parse(text):
    lines=text.splitlines();check(lines and lines[0]=="CS_AOT_V1","wrong manifest version")
    check(len(lines)<=1000000,"manifest too large")
    meta={}; funcs=[]; imports=[]; objects=[]
    for line in lines[1:]:
        p=line.split(" ");key=p[0]
        if key in ("target","rpx","entry","patch"):
            check(len(p)==2 and key not in meta,"bad/duplicate metadata")
            meta[key]=p[1]
        elif key=="function":
            check(len(p)==3 and ADDR.fullmatch(p[1]) and FN.fullmatch(p[2]),"bad function")
            funcs.append((p[1],p[2]))
        elif key=="import":
            check(len(p)==7 and ADDR.fullmatch(p[1]) and ADDR.fullmatch(p[2]) and p[3] in ("0","1"),"bad import")
            flag=p[3]=="1"
            check((flag and IMP.fullmatch(p[4]) and p[1]==p[2]) or (not flag and p[4]=="-"),"invalid function/data import")
            imports.append((p[1],p[2],flag,p[4],identity(p[5]),identity(p[6])))
        elif key=="object":
            check(len(p)==2 and OBJ.fullmatch(p[1]),"unsafe object path")
            objects.append(p[1])
        else:raise ValueError("unknown manifest row")
    check(set(meta)=={"target","rpx","entry","patch"} and meta["target"]=="arm64-apple-ios15.0" and
          SHA.fullmatch(meta["rpx"]) and SHA.fullmatch(meta["patch"]) and ADDR.fullmatch(meta["entry"]),"bad build metadata")
    check(funcs and objects and funcs==sorted(funcs) and imports==sorted(imports),"missing/unsorted output")
    check(len({a for a,s in funcs})==len(funcs) and len({s for a,s in funcs})==len(funcs),"duplicate guest function")
    check(meta["entry"] in {a for a,s in funcs},"entry not present")
    check(len({x[0] for x in imports})==len(imports) and len(set(objects))==len(objects),"duplicate object/import slot")
    seen={}
    for _,_,flag,s,lib,name in imports:
        if flag:
            check(s not in seen or seen[s]==(lib,name),"collision in import symbol")
            seen[s]=(lib,name)
    return meta,funcs,imports,objects
def macho_symbols(data):
    check(len(data)>=32,"truncated Mach-O")
    magic,cpu,sub,filetype,ncmd,cmdbytes,_,_=struct.unpack_from("<8I",data)
    check(magic==0xfeedfacf and cpu==0x100000c and (sub&0xffffff)==0 and filetype==1,"not baseline arm64 Mach-O object")
    check(ncmd<=1024 and cmdbytes<=len(data)-32,"bad load commands")
    pos=32;end=32+cmdbytes;platform=None;symtab=None
    for _ in range(ncmd):
        check(pos+8<=end,"short command")
        cmd,n=struct.unpack_from("<2I",data,pos)
        check(n>=8 and pos+n<=end,"invalid load-command length")
        if cmd==0x32: # LC_BUILD_VERSION
            check(n>=24 and platform is None,"bad build version")
            platform,minimum,sdk,tools=struct.unpack_from("<4I",data,pos+8)
            check(platform==2 and minimum==0x000f0000,"requires iPhoneOS 15.0 device")
        elif cmd==0x25:
            raise ValueError("legacy version-min command is ambiguous on ARM64; require explicit iPhoneOS platform")
        elif cmd==2:
            check(n>=24 and symtab is None,"bad symtab")
            symtab=struct.unpack_from("<4I",data,pos+8)
        pos+=n
    check(pos==end and platform==2 and symtab is not None,"missing iPhoneOS platform or symbol table")
    so,ns,st,sz=symtab;check(so+ns*16<=len(data) and st+sz<=len(data),"truncated symbol table")
    defined=[];undefined=[]
    for i in range(ns):
        strx,type_,section,desc,value=struct.unpack_from("<IBBHQ",data,so+16*i)
        if (type_&0xe0) or not(type_&1) or not strx:continue
        check(strx<sz,"invalid symbol string");i0=st+strx;i1=data.find(b"\0",i0,st+sz);check(i1>=0,"unterminated symbol")
        name=data[i0:i1].decode("ascii")
        if type_&0x0e==0:undefined.append(name)
        else:defined.append(name)
    return defined,undefined
def validate_objects(directory,parsed):
    meta,funcs,imports,objects=parsed
    symbols=collections.Counter();undef=set()
    for name in objects:
        p=directory/name
        check(p.is_file() and not p.is_symlink(),f"missing regular object: {name}")
        check(p.stat().st_size<=512<<20,"oversize object")
        data=p.read_bytes()
        check(hashlib.sha1(data).hexdigest()[:16]==OBJ.fullmatch(name)[1],f"object content hash mismatch: {name}")
        defs,refs=macho_symbols(data);symbols.update(defs);undef.update(refs)
    for _,symbol in funcs:check(symbols["_"+symbol]==1,f"missing/duplicate compiled definition: {symbol}")
    check("_g_ppc_mem_base" in undef,"generated code lacks dynamic guest-memory base")
    check(not any(x in undef or x in symbols for x in ("_LLVMOrcCreateLLJIT","_mmap","_mprotect","_dlopen","_dlsym")),
          "unexpected runtime code-loading symbols")
    # External imports/hooks are resolved by the real static app linker; never
    # silently replace with guessed stubs. Return inspectable private list.
    return sorted(undef-set(symbols))
def cquote(b):
    return '"'+''.join(chr(x) if 32<=x<127 and x not in (34,92) else "\\%03o"%x for x in b)+'"'
def table(parsed):
    meta,funcs,imports,objects=parsed
    lines=['// Generated from the same private, analyzed AOT plan. Do not publish.', '#include "recomp_table.h"','extern "C" {']
    declarations=sorted({s for _,s in funcs}|{s for _,_,flag,s,_,_ in imports if flag})
    lines.extend(f'void {s}(Cpu*);' for s in declarations)
    lines.extend(['static const RecompEntry cs_entries[] = {'])
    lines.extend(f'    {{0x{a}u, &{s}}},' for a,s in funcs)
    lines.append('};')
    if imports:
        lines.append('static const RecompImport cs_imports[] = {')
        for slot,addr,flag,s,lib,name in imports:
            fn="&"+s if flag else "nullptr"
            lines.append(f'    {{0x{slot}u, 0x{addr}u, {cquote(lib)}, {cquote(name)}, {int(flag)}, {fn}}},')
        lines.append('};')
    lines.extend([
        'const RecompEntry* g_recomp_funcs=cs_entries;',
        f'unsigned g_recomp_func_count={len(funcs)}u;',
        'const RecompImport* g_recomp_imports='+('cs_imports;' if imports else 'nullptr;'),
        f'unsigned g_recomp_import_count={len(imports)}u;',
        f'uint32_t g_recomp_entry_point=0x{meta["entry"]}u;',
        f'extern const char cs_aot_rpx_sha256[]="{meta["rpx"]}";',
        f'extern const char cs_aot_builtin_patch_sha256[]="{meta["patch"]}";',
        '}'])
    return "\n".join(lines)+"\n"
def run(manifest,out):
    check(manifest.is_file() and manifest.stat().st_size<=64<<20,"missing/oversize manifest")
    parsed=parse(manifest.read_text())
    external=validate_objects(manifest.parent,parsed)
    check(out.is_dir() and not list(out.iterdir()),"provide empty output directory")
    (out/"cs_static_table.cpp").write_text(table(parsed))
    (out/"objects.txt").write_text("\n".join(str((manifest.parent/name).resolve()) for name in parsed[3])+"\n")
    (out/"unresolved.txt").write_text("\n".join(external)+"\n")
    print(f"Checked {len(parsed[3])} iPhoneOS arm64 objects; emitted exact table with {len(parsed[1])} guest entries and {len(parsed[2])} imports. Link-time unresolved runtime symbols: {len(external)}")
if __name__=="__main__":
    a=argparse.ArgumentParser();a.add_argument("manifest",type=pathlib.Path);a.add_argument("out",type=pathlib.Path);args=a.parse_args()
    try:run(args.manifest.resolve(),args.out.resolve())
    except (OSError,ValueError,UnicodeError,struct.error) as e:sys.exit(str(e))

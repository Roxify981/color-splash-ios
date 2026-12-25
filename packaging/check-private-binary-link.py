#!/usr/bin/env python3
"""Inspect actual private iPhoneOS binary-only link; never sign, install, or publish."""
import argparse,hashlib,importlib.util,json,os,pathlib,plistlib,re,stat,struct,subprocess,sys

ROOTS={'_g_recomp_funcs','_g_recomp_func_count','_g_recomp_imports','_g_recomp_import_count','_g_recomp_entry_point','_cs_aot_rpx_sha256','_cs_aot_builtin_patch_sha256'}
OBJ=re.compile(r'^\[\s*(\d+)\]\s+(.+)$',re.ASCII)
SYM=re.compile(r'^0x[0-9A-Fa-f]+\s+0x[0-9A-Fa-f]+\s+\[\s*(\d+)\]\s+(\S+)\s*$',re.ASCII)

def check(ok,message):
    if not ok:raise ValueError(message)

def sha(path):
    h=hashlib.sha256()
    with pathlib.Path(path).open('rb') as f:
        for data in iter(lambda:f.read(1<<20),b''):h.update(data)
    return h.hexdigest()

def load(name,path):
    spec=importlib.util.spec_from_file_location(name,path)
    m=importlib.util.module_from_spec(spec);spec.loader.exec_module(m);return m

def command(args):
    result=subprocess.run(args,capture_output=True,check=False)
    check(result.returncode==0,'private device verification subprocess failed')
    # Apple nm/otool can emit non-UTF8 bytes in unrelated tool output.
    # Surrogateescape is reversible (not replacement/ignore) and leaves every
    # required ASCII AOT symbol/path exact for the strict checks below.
    return result.stdout.decode('utf-8',errors='surrogateescape')

def device_exe(path,minimum):
    v=[int(x) for x in minimum.split('.')];v += [0]*(3-len(v))
    check(len(v)==3 and v[0]<65536 and v[1]<256 and v[2]<256,'invalid device version')
    ver=v[0]<<16|v[1]<<8|v[2]
    with path.open('rb') as f:
        h=f.read(32);check(len(h)==32,'truncated executable')
        magic,cpu,sub,kind,num,sz,flags,_=struct.unpack('<8I',h)
        check(magic==0xfeedfacf and cpu==0x0100000c and (sub&0xffffff)==0 and kind==2,'not thin arm64 device executable')
        check(0<num<=65536 and 8*num<=sz<=16<<20,'bad executable load command table')
        buf=f.read(sz);check(len(buf)==sz,'truncated executable commands')
    off=0;build=[];entry=0
    for _ in range(num):
        check(off+8<=len(buf),'truncated load command');cmd,n=struct.unpack_from('<2I',buf,off)
        check(n>=8 and n%8==0 and off+n<=len(buf),'invalid load command size')
        if cmd==0x32:
            check(n>=24,'truncated build version')
            platform,minimum_raw,sdk,tools=struct.unpack_from('<4I',buf,off+8)
            check(tools<=(n-24)//8,'invalid build version tools')
            build.append((platform,minimum_raw,sdk))
        if cmd==0x25: raise ValueError('legacy ambiguous minimum-OS command')
        if cmd==0x80000028:
            check(n>=24,'truncated entry point');entry+=1
        off+=n
    check(off==sz and len(build)==1 and build[0][0]==2 and build[0][1]==ver and build[0][2]>=ver and entry==1,'wrong physical iPhoneOS platform/minimum or entry')

def linkmap(path,archive,guests,imports,sites,helpers):
    objects={};live={};section=None;arch=None
    with path.open(encoding='utf-8',errors='surrogateescape',newline='') as f:
        for line in f:
            line=line.strip(' \t\r\n')
            if line.startswith('# Arch:'):
                check(arch is None,'duplicate Apple link-map architecture');arch=line.split(':',1)[1].strip(' \t\r\n')
            if line.startswith('# Object files:'):section='objects';continue
            if line.startswith('# Symbols:'):section='symbols';continue
            if line.startswith('# Dead Stripped Symbols:'):section='dead';continue
            if line.startswith('# Sections:'):section='sections';continue
            if line.startswith('#'):continue
            if section=='objects':
                m=OBJ.match(line)
                if m:
                    index=int(m.group(1));check(index not in objects,'duplicate Apple link-map object index');objects[index]=m.group(2)
            if section=='symbols':
                m=SYM.match(line)
                if m:live.setdefault(m.group(2),[]).append(int(m.group(1)))
    check(arch=='arm64','not arm64 link map')
    archive=archive.resolve(strict=True)
    check(archive.is_file(),'missing expected generated archive')
    member_matches=load('cs_aot_link_map',pathlib.Path(__file__).resolve().with_name('check_aot_link_map.py')).archive_member_matches
    for name in ROOTS|guests:
        ids=live.get(name,[]);check(len(ids)==1 and member_matches(objects.get(ids[0],''),archive),'missing or incorrect-provenance AOT root/guest function')
    for name in imports|sites|helpers:
        ids=live.get(name,[]);check(len(ids)==1 and ids[0] in objects,'missing or duplicate native import/hook symbol')
        provider=objects[ids[0]]
        check(not re.search(r'(?:/apple-smoke/|/Prototypes/|/tests/|fixture)',provider,re.I),'synthetic or prototype runtime provider')
        check(not member_matches(provider,archive),'external native obligation was not supplied by actual runtime')
    return {'roots':len(ROOTS),'guest_functions':len(guests),'function_imports':len(imports),'native_sites':len(sites),'runtime_helpers':len(helpers),'external_runtime':len(imports|sites|helpers)}

def inventory(app,executable):
    check(app.is_dir() and app.suffix=='.app' and not app.is_symlink(),'missing real app executable bundle')
    rows=[];size=0;required={executable,'Info.plist','Frameworks/MoltenVK.framework/MoltenVK','Frameworks/MoltenVK.framework/Info.plist'};optional={'PkgInfo'};forbidden={'game','fixedpatches','assets.car','assets.xcassets','embedded.mobileprovision','_codesignature'}
    for p in sorted(app.rglob('*')):
        rel=p.relative_to(app);name=rel.as_posix()
        check(not p.is_symlink() and rel.parts[0].lower() not in forbidden and not any('\\' in c or any(ord(v)<32 for v in c) for c in rel.parts),'unexpected link-only bundle content')
        s=p.stat()
        if stat.S_ISDIR(s.st_mode):continue
        check(stat.S_ISREG(s.st_mode) and s.st_nlink==1 and name in required|optional,'unexpected file outside strict executable-only allowlist: '+repr(name))
        if name=='PkgInfo':check(s.st_size==8 and p.read_bytes().startswith(b'APPL'),'invalid generic app package metadata')
        size+=s.st_size;check(len(rows)<10000 and size<=2<<30,'oversize binary-only bundle')
        rows.append({'path':name,'bytes':s.st_size,'mode':stat.S_IMODE(s.st_mode),'sha256':sha(p)})
    check(required<={x['path'] for x in rows},'missing required executable-only bundle file')
    return rows

def bundle_inventory_and_device(app,bundle_id,minimum):
    base=pathlib.Path(__file__).resolve().parent
    info=plistlib.loads((app/'Info.plist').read_bytes());name=info.get('CFBundleExecutable')
    check(isinstance(name,str) and name not in ('','.','..') and '/' not in name and '\\' not in name,'bad executable name')
    files=inventory(app,name)
    check(info.get('CFBundlePackageType')=='APPL' and info.get('CFBundleDisplayName')=='Paper Mario: Color Splash' and info.get('CFBundleIdentifier')==bundle_id and info.get('CFBundleSupportedPlatforms')==['iPhoneOS'],'wrong title/app identity')
    check(all(info.get(k) is True for k in ('CADisableMinimumFrameDurationOnPhone','UIFileSharingEnabled','LSSupportsOpeningDocumentsInPlace')),'missing required app flags')
    families=info.get('UIDeviceFamily')
    check(info.get('MinimumOSVersion')==minimum and type(families) is list and len(families)==2 and all(type(x) is int for x in families) and set(families)=={1,2},'wrong iPhone/iPad minimum OS or supported device families')
    device_exe(app/name,minimum)
    framework_info=plistlib.loads((app/'Frameworks/MoltenVK.framework/Info.plist').read_bytes())
    check(framework_info.get('CFBundleExecutable')=='MoltenVK' and framework_info.get('CFBundlePackageType')=='FMWK','wrong embedded MoltenVK framework metadata')
    mvk=load('mvk',base/'check_mvk_xcframework.py');mvk.inspect_macho(app/'Frameworks/MoltenVK.framework/MoltenVK',minimum)
    return name,files

def run(a):
    check(sys.platform=='darwin','actual Xcode SDK link proof requires macOS')
    base=pathlib.Path(__file__).resolve().parent;support=base.parent
    check(a.marker.is_file() and a.marker.name=='CS_PRIVATE_BINARY_LINK_ONLY.txt' and 'No Game resources, icon' in a.marker.read_text(),'missing dedicated binary stage marker')
    check(not a.output.exists(),'fresh private proof path required')
    print('Link proof: verifying exact owner archive/native hook binding.',flush=True)
    command([sys.executable,'-B',str(support/'Runtime/PaintSplashIOS/private_link_binding.py'),'verify','--archive',str(a.archive),'--settings',str(a.settings),'--binding',str(a.binding),'--inspect-device-nm'])
    command([sys.executable,'-B',str(support/'Runtime/cmake/check_ios_archive.py'),str(a.archive),'--deployment',a.minimum])
    bound=json.loads(a.binding.read_text())
    check(bound['archive_sha256']==sha(a.archive),'archive identity differs from verified owner binding')
    cover=bound['coverage'];check(cover['unhandled']==0,'unhandled title instructions')
    print('Link proof: inspecting actual archive symbol table.',flush=True)
    defined=command(['xcrun','--sdk','iphoneos','nm','-gU',str(a.archive)])
    undefined=command(['xcrun','--sdk','iphoneos','nm','-u',str(a.archive)])
    defs=set(re.findall(r'(?am)(?:^|[ \t])(_[^\s:]+)$',defined))
    undefs=set(re.findall(r'(?am)(?:^|[ \t])(_[^\s:]+)$',undefined))
    extern=undefs-defs
    guests={x for x in defs if re.fullmatch(r'_f_(?:E)?[0-9A-Fa-f]{8}',x)}
    imports={x for x in extern if re.fullmatch(r'_imp_[A-Za-z0-9_]+',x)}
    sites={x for x in extern if re.fullmatch(r'_site_[0-9A-Fa-f]{8}',x)}
    helpers=extern-imports-sites
    check(len(guests)==cover['functions'] and len(imports)==cover['function_imports'] and len(sites)==cover['site_reference_count'] and {'_'+s for s in bound['expected_native_sites']}<=sites,'actual native archive coverage differs')
    # Review all remaining genuine native external references. The final
    # independently verified production archive has ten PPC runtime helpers /
    # data tables in addition to all imports and exact native site callbacks.
    check(len(helpers)==10 and len(extern)==458,'actual whole-archive native obligation count differs')
    print('Link proof: verifying live Apple link-map symbols and archive provenance.',flush=True)
    counts=linkmap(a.link_map,a.archive,guests,imports,sites,helpers)
    print('Link proof: verifying executable-only app inventory and device platform.',flush=True)
    name,files=bundle_inventory_and_device(a.app,a.bundle_id,a.minimum)
    deps=command(['xcrun','--sdk','iphoneos','otool','-L',str(a.app/name)])
    check(not re.search(r'(?:libLLVM|libclang|libMoltenVK\.dylib|/opt/homebrew/|/usr/local/|/AppKit\.framework/|/Cocoa\.framework/)',deps,re.I),'unexpected compiler or desktop dependency')
    commands=command(['xcrun','--sdk','iphoneos','otool','-l',str(a.app/name)])
    paths=set(re.findall(r'(?m)^\s*path (.+?) \(offset \d+\)\s*$',commands))
    check({'@executable_path/Frameworks','/usr/lib/swift'}<=paths,'missing device framework or Swift system runpaths')
    receipt={'schema':'cs-private-native-link-proof-v1','stage':'real-unsigned-device-binary-link-not-an-ipa','app_name':a.app.name,'bundle_id':a.bundle_id,'minimum_ios':a.minimum,'executable':name,'archive_sha256':bound['archive_sha256'],'binding_sha256':sha(a.binding),'link_map_sha256':sha(a.link_map),'archive_path':str(a.archive.resolve(strict=True)),'coverage':counts,'files':files}
    fd=os.open(a.output,os.O_WRONLY|os.O_CREAT|os.O_EXCL,0o600)
    with os.fdopen(fd,'w') as f:json.dump(receipt,f,indent=2,sort_keys=True);f.write('\n');f.flush();os.fsync(f.fileno())
    print('Actual ARM64 device binary link, seven AOT roots and native symbol coverage verified. No game resources, icon, signed IPA, boot or device claim.')

if __name__=='__main__':
    p=argparse.ArgumentParser(description=__doc__)
    for name in ('app','link-map','archive','settings','binding','marker','output'):p.add_argument('--'+name,type=pathlib.Path,required=True)
    p.add_argument('--minimum',default='15.0');p.add_argument('--bundle-id',required=True)
    try:run(p.parse_args())
    except (OSError,ValueError,KeyError,TypeError,AttributeError,plistlib.InvalidFileException) as e:
        sys.exit('Private device binary-link proof failed: '+str(e))

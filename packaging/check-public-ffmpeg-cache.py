#!/usr/bin/env python3
"""Public-only device FFmpeg SDK closure cache, verified before private inputs.
Never inspect or cache a private build directory, title archive, or ciphertext.
"""
import argparse,hashlib,json,os,pathlib,re,shutil,stat,subprocess,sys
SOURCE='ca9648b3add91f598ae8fecdddc18d8e58adc210efff22fd14a3ed39664aa7da'
SCHEMA='cs-public-ffmpeg-ios-sdk-cache-v1'
HEX=re.compile(r'^[0-9a-f]{64}$')
HEADERS=('include/libavcodec','include/libavutil')
LIBS={'lib/libavcodec.a','lib/libavutil.a'}
MAX_COUNT=800
MAX_TOTAL=1<<30

def need(ok,msg):
    if not ok:raise ValueError(msg)

def unique(pairs):
    out={}
    for k,v in pairs:
        need(k not in out,'duplicate cache manifest field');out[k]=v
    return out

def digest(p):
    h=hashlib.sha256()
    with p.open('rb') as f:
        for b in iter(lambda:f.read(1<<20),b''):h.update(b)
    return h.hexdigest()

def ordinary(p):
    if p.is_symlink():raise ValueError('cache contains symlink')
    s=p.lstat();need(stat.S_ISREG(s.st_mode) and s.st_nlink==1,'cache contains a nonordinary file')
    return s.st_size

def header_name(path):
    p=pathlib.PurePosixPath(path)
    return len(p.parts)>=3 and '/'.join(p.parts[:2]) in HEADERS and all(re.fullmatch(r'[A-Za-z0-9_.-]+',c) and c not in ('.','..') for c in p.parts) and p.suffix=='.h'

def source_inventory(root):
    need(root.is_dir() and not root.is_symlink(),'missing exact public FFmpeg install')
    for parent in ('include','lib'):
        p=root/parent;need(p.is_dir() and not p.is_symlink(),'invalid public closure parent directory')
    files=[]
    for name in HEADERS:
        base=root/name;need(base.is_dir() and not base.is_symlink(),'missing FFmpeg public headers')
        for p in sorted(base.rglob('*')):
            need(not p.is_symlink(),'unexpected source header symlink')
            if p.is_dir():continue
            name=p.relative_to(root).as_posix();need(header_name(name),'unexpected FFmpeg public header filename');files.append(name)
    files+=sorted(LIBS)
    return files

def inventory(root,checking=False):
    rows=[];total=0
    files=source_inventory(root)
    for name in files:
        p=root/name;size=ordinary(p);need(0<size<=(1<<20 if header_name(name) else 512<<20),'oversize cache file')
        rows.append({'path':name,'bytes':size,'sha256':digest(p)});total+=size
    need(len(rows)<=MAX_COUNT and total<=MAX_TOTAL and all(x in files for x in ['include/libavcodec/avcodec.h','include/libavutil/avutil.h']),'unexpected public dependency closure size')
    if checking:
        expected={x['path'] for x in rows}|{'manifest.json'}
        actual=set();allowed_dirs={str(pathlib.PurePosixPath(name).parent) for name in expected}
        allowed_dirs|={str(a) for d in list(allowed_dirs) for a in pathlib.PurePosixPath(d).parents}
        for p in root.rglob('*'):
            need(not p.is_symlink(),'unexpected public dependency cache symlink')
            name=p.relative_to(root).as_posix()
            if p.is_dir():need(name in allowed_dirs,'unexpected public cache directory')
            else:ordinary(p);actual.add(name)
        need(expected==actual,'unexpected private/cache file beyond exact public SDK closure')
    return sorted(rows,key=lambda x:x['path'])

def identity(recipe,sdk):
    need(HEX.fullmatch(recipe) and HEX.fullmatch(sdk),'invalid public cache identity')
    return {'schema':SCHEMA,'source_sha256':SOURCE,'build_recipe_sha256':recipe,'sdk_identity_sha256':sdk,'target':'arm64-apple-ios15.0'}

def inspect(root):
    checker=pathlib.Path(__file__).resolve().parents[1]/'Runtime/cmake/check_ios_archive.py'
    for name in sorted(LIBS):
        result=subprocess.run([sys.executable,'-B',str(checker),str(root/name),'--deployment','15.0'],stdout=subprocess.DEVNULL,stderr=subprocess.DEVNULL)
        need(result.returncode==0,'cache archive is not verified arm64 iPhoneOS static code')

def verify(root,recipe,sdk):
    need(root.name=='cs-public-ffmpeg-cache' and root.is_dir() and not root.is_symlink(),'missing exact public cache directory')
    p=root/'manifest.json';need(0<ordinary(p)<=1<<20,'invalid public cache manifest')
    m=json.loads(p.read_text(),object_pairs_hook=unique);expected=identity(recipe,sdk);expected['files']=inventory(root,checking=True)
    need(m==expected,'public SDK cache closure provenance/hash inventory differs');inspect(root)
    return len(expected['files'])

def create(src,root,recipe,sdk):
    need(not root.exists() and not root.is_symlink() and root.name=='cs-public-ffmpeg-cache','fresh exact public-only cache directory required')
    need(src.name=='install' and src.parent.name=='cs-device-ffmpeg','refuse non-FFmpeg build path')
    need(src.parent.parent.resolve()==root.parent.resolve(),'public-only cache must be alongside exact device FFmpeg build install')
    root.mkdir(mode=0o700)
    try:
        rows=inventory(src)
        for row in rows:
            a=src/row['path'];b=root/row['path'];b.parent.mkdir(parents=True,exist_ok=True)
            shutil.copyfile(a,b);b.chmod(0o600)
        m=identity(recipe,sdk);m['files']=rows
        p=root/'manifest.json'
        with p.open('x') as f:json.dump(m,f,sort_keys=True,separators=(',',':'));f.write('\n');f.flush();os.fsync(f.fileno())
        p.chmod(0o600)
        return verify(root,recipe,sdk)
    except BaseException:
        shutil.rmtree(root)
        raise

if __name__=='__main__':
    p=argparse.ArgumentParser(description=__doc__);p.add_argument('mode',choices=['create','verify']);p.add_argument('cache',type=pathlib.Path);p.add_argument('--recipe',required=True);p.add_argument('--sdk',required=True);p.add_argument('--source-install',type=pathlib.Path)
    a=p.parse_args()
    try:
        if a.mode=='create':need(a.source_install is not None,'missing actual public FFmpeg install');n=create(a.source_install,a.cache,a.recipe,a.sdk)
        else:need(a.source_install is None,'unexpected source install path');n=verify(a.cache,a.recipe,a.sdk)
        print(f'Verified public-only iPhoneOS FFmpeg decoder closure: {n} files; no private inputs')
    except (OSError,ValueError,KeyError,TypeError,UnicodeError) as e:sys.exit(f'Public SDK closure verification failed: {e}')

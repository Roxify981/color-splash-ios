#!/usr/bin/env python3
"""Stream exact proof-bound binary output (or private diagnostics) to authenticated encryption."""
import argparse,hashlib,io,json,os,pathlib,stat,sys,tarfile

def digest(path):
    h=hashlib.sha256()
    with path.open('rb') as f:
        for b in iter(lambda:f.read(1<<20),b''):h.update(b)
    return h.hexdigest()

def entry(tar,name,path,mode=0o600):
    s=path.lstat()
    if not stat.S_ISREG(s.st_mode) or path.is_symlink() or s.st_nlink!=1:raise ValueError('invalid output member')
    item=tarfile.TarInfo(name);item.mode=mode;item.size=s.st_size
    with path.open('rb') as f:tar.addfile(item,f)

def data(tar,name,bytes_):
    item=tarfile.TarInfo(name);item.mode=0o600;item.size=len(bytes_);tar.addfile(item,io.BytesIO(bytes_))

def result(args,stream):
    with tarfile.open(fileobj=stream,mode='w|gz',compresslevel=6) as t:
        if args.status=='link-failed':
            diag=args.diagnostics
            if diag is None:
                data(t,'result.json',json.dumps({'schema':'cs-encrypted-native-link-result-v1','status':'link-failed','diagnostics_included':False},sort_keys=True).encode()+b'\n')
                return
            if not diag.is_file() or diag.is_symlink():raise ValueError('missing private diagnostics')
            # Bound only private encrypted diagnostics; no raw output to public logs.
            maxbytes=8<<20
            with diag.open('rb') as f:
                n=diag.stat().st_size
                if n>maxbytes: f.seek(n-maxbytes)
                tail=f.read(maxbytes)
            data(t,'result.json',json.dumps({'schema':'cs-encrypted-native-link-result-v1','status':'link-failed','diagnostics_included':True,'diagnostics_truncated':n>maxbytes},sort_keys=True).encode()+b'\n')
            data(t,'diagnostics.txt',tail)
            return
        proof=json.loads(args.proof.read_text())
        if proof.get('schema')!='cs-private-native-link-proof-v1' or proof.get('stage')!='real-unsigned-device-binary-link-not-an-ipa':raise ValueError('wrong proof stage')
        if proof.get('app_name')!=args.app.name or proof.get('link_map_sha256')!=digest(args.link_map):raise ValueError('link proof identity mismatch')
        required={proof['executable'],'Info.plist','Frameworks/MoltenVK.framework/MoltenVK','Frameworks/MoltenVK.framework/Info.plist'}
        allowed=required|{'PkgInfo'};rows=proof['files'];names={x['path'] for x in rows}
        actual={p.relative_to(args.app).as_posix() for p in args.app.rglob('*') if p.is_file()}
        if names!=actual or not required<=names<=allowed or len(rows)!=len(names):raise ValueError('unexpected binary-only output resources')
        for row in rows:
            path=args.app/row['path'];st=path.lstat()
            if not stat.S_ISREG(st.st_mode) or path.is_symlink() or st.st_nlink!=1 or st.st_size!=row['bytes'] or digest(path)!=row['sha256'] or stat.S_IMODE(st.st_mode)!=row['mode']:raise ValueError('actual binary-only member differs from proof')
        data(t,'result.json',json.dumps({'schema':'cs-encrypted-native-link-result-v1','status':'linked-device-binary-only','proof_sha256':digest(args.proof)},sort_keys=True).encode()+b'\n')
        entry(t,'link-proof.json',args.proof);entry(t,'link-map.txt',args.link_map)
        for row in rows:entry(t,'app/'+proof['app_name']+'/'+row['path'],args.app/row['path'],row['mode'])

if __name__=='__main__':
    p=argparse.ArgumentParser();p.add_argument('--status',choices=['link-failed','linked-device-binary-only'],required=True)
    for n in ('diagnostics','app','proof','link-map'):p.add_argument('--'+n,type=pathlib.Path)
    try:result(p.parse_args(),sys.stdout.buffer)
    except (OSError,ValueError,TypeError,KeyError,AttributeError,tarfile.TarError,json.JSONDecodeError):sys.exit('Encrypted link-result packing failed.')

#!/usr/bin/env python3
"""Stream exact proof-bound or proof-pending device code into authenticated encryption.
Only genuine successful Xcode builds may yield a device binary checkpoint. A
pending checkpoint is NOT a link proof, signed IPA or playable/device claim.
"""
import argparse,hashlib,importlib.util,io,json,os,pathlib,re,stat,sys,tarfile

HEX=re.compile(r'^[0-9a-f]{64}$',re.ASCII)

def check(ok,reason):
    if not ok:raise ValueError(reason)

def digest(path):
    h=hashlib.sha256()
    with path.open('rb') as f:
        for b in iter(lambda:f.read(1<<20),b''):h.update(b)
    return h.hexdigest()

def ordinary(path):
    s=path.lstat()
    check(stat.S_ISREG(s.st_mode) and not path.is_symlink() and s.st_nlink==1,'invalid ordinary output member')
    return s

def entry(tar,name,path,mode=0o600):
    s=ordinary(path);item=tarfile.TarInfo(name);item.mode=mode;item.size=s.st_size
    with path.open('rb') as f:tar.addfile(item,f)

def data(tar,name,bytes_):
    item=tarfile.TarInfo(name);item.mode=0o600;item.size=len(bytes_);tar.addfile(item,io.BytesIO(bytes_))

def jsonbytes(obj):return json.dumps(obj,sort_keys=True).encode()+b'\n'

def diagnostics(path):
    if path is None:return {'diagnostics_included':False},None
    s=ordinary(path);limit=8<<20
    with path.open('rb') as f:
        if s.st_size>limit:f.seek(s.st_size-limit)
        tail=f.read(limit)
    return {'diagnostics_included':True,'diagnostics_truncated':s.st_size>limit},tail

def exact_app_rows(app,record):
    check(record.get('app_name')==app.name and app.is_dir() and not app.is_symlink(),'actual binary app identity mismatch')
    exe=record.get('executable');check(isinstance(exe,str) and exe not in ('','.','..') and '/' not in exe and '\\' not in exe,'invalid executable name')
    required={exe,'Info.plist','Frameworks/MoltenVK.framework/MoltenVK','Frameworks/MoltenVK.framework/Info.plist'}
    allowed=required|{'PkgInfo'};rows=record['files'];names={x['path'] for x in rows}
    for p in app.rglob('*'):check(not p.is_symlink(),'unexpected app symlink')
    actual={p.relative_to(app).as_posix() for p in app.rglob('*') if p.is_file()}
    check(names==actual and required<=names<=allowed and len(rows)==len(names),'unexpected binary-only output resources')
    total=0
    for row in rows:
        check(set(row)=={'path','bytes','sha256','mode'},'unexpected checkpoint inventory fields')
        path=app/row['path'];st=ordinary(path);total+=st.st_size
        check(type(row['bytes']) is int and type(row['mode']) is int and isinstance(row['sha256'],str) and HEX.fullmatch(row['sha256']) and st.st_size==row['bytes'] and digest(path)==row['sha256'] and stat.S_IMODE(st.st_mode)==row['mode'],'actual binary-only member differs from verified inventory')
    check(total<=2<<30,'oversize binary-only output');return rows

def build_candidate(args):
    check(sys.platform=='darwin','candidate requires genuine macOS device build')
    check(args.build_marker is not None and args.archive is not None and args.binding is not None and args.binary_marker is not None,'missing actual build/checkpoint identities')
    check(isinstance(args.bundle_id,str) and re.fullmatch(r'[A-Za-z0-9-]+(?:\.[A-Za-z0-9-]+)+',args.bundle_id) and args.minimum=='15.0','candidate target identity missing')
    check(not any(p.is_symlink() for p in (args.app,args.link_map,args.archive,args.binding,args.binary_marker)),'unexpected symlink in actual candidate paths')
    work=args.build_marker.parent.resolve(strict=True)
    check(args.build_marker.name=='xcode-build-succeeded.private.json','expected genuine successful build marker')
    ordinary(args.build_marker);marker=json.loads(args.build_marker.read_text())
    check(set(marker)=={'schema','app','link_map'} and marker['schema']=='cs-native-build-succeeded-v1','invalid successful Xcode build marker')
    project=(work/'config/project').resolve(strict=True);app=args.app.resolve(strict=True);linkmap=args.link_map.resolve(strict=True)
    check(app.name=='paintsplash.app' and app.is_relative_to(project) and linkmap.is_relative_to(project) and marker['app']==str(app) and marker['link_map']==str(linkmap),'not the actual unique completed Xcode build output')
    ordinary(args.binary_marker)
    check(args.binary_marker.resolve(strict=True)==(project/'CS_PRIVATE_BINARY_LINK_ONLY.txt').resolve(strict=True) and 'No Game resources, icon' in args.binary_marker.read_text(),'missing exact binary-only build marker')
    archive=args.archive.resolve(strict=True);binding=args.binding.resolve(strict=True)
    check(archive==(work/'input/title.a').resolve(strict=True) and binding==(work/'input/binding.json').resolve(strict=True),'wrong private link binding inputs')
    ordinary(archive);ordinary(binding);ordinary(linkmap);check(linkmap.stat().st_size<=128<<20 and linkmap.stat().st_size>0,'invalid link-map size')
    bound=json.loads(binding.read_text());sha=digest(archive)
    check(bound.get('schema')=='cs-private-binary-link-v1' and bound.get('stage')=='binary-link-only-not-an-ipa' and bound.get('archive_sha256')==sha and bound.get('coverage',{}).get('unhandled')==0,'actual archive/binding identity differs')
    checker=pathlib.Path(__file__).resolve().with_name('check-private-binary-link.py');spec=importlib.util.spec_from_file_location('cs_private_device_checkpoint',checker);module=importlib.util.module_from_spec(spec);spec.loader.exec_module(module)
    exe,files=module.bundle_inventory_and_device(app,args.bundle_id,args.minimum)
    candidate={'schema':'cs-private-native-link-candidate-v1','stage':'actual-device-build-complete-proof-pending-not-an-ipa','app_name':app.name,'bundle_id':args.bundle_id,'minimum_ios':args.minimum,'executable':exe,'archive_sha256':sha,'binding_sha256':digest(binding),'link_map_sha256':digest(linkmap),'archive_path':str(archive),'files':files}
    exact_app_rows(app,candidate)
    return candidate

def result(args,stream):
    if args.status=='proof-pending-device-binary-only':
        # The same authorized binary paths, exact raw map and binding hashes,
        # no additional title files. This differs from final proof by status
        # only: the independent local verifier must prove coverage first.
        candidate=build_candidate(args);raw=jsonbytes(candidate);diagnostic_fields,tail=diagnostics(args.diagnostics)
        meta={'schema':'cs-encrypted-native-link-result-v1','status':args.status,'candidate_sha256':hashlib.sha256(raw).hexdigest(),**diagnostic_fields}
        with tarfile.open(fileobj=stream,mode='w|gz',compresslevel=6) as t:
            data(t,'result.json',jsonbytes(meta));data(t,'link-candidate.json',raw);entry(t,'link-map.txt',args.link_map)
            for row in candidate['files']:entry(t,'app/'+candidate['app_name']+'/'+row['path'],args.app/row['path'],row['mode'])
            if tail is not None:data(t,'diagnostics.txt',tail)
        return
    with tarfile.open(fileobj=stream,mode='w|gz',compresslevel=6) as t:
        if args.status=='link-failed':
            fields,tail=diagnostics(args.diagnostics)
            data(t,'result.json',jsonbytes({'schema':'cs-encrypted-native-link-result-v1','status':'link-failed',**fields}))
            if tail is not None:data(t,'diagnostics.txt',tail)
            return
        proof=json.loads(args.proof.read_text())
        check(proof.get('schema')=='cs-private-native-link-proof-v1' and proof.get('stage')=='real-unsigned-device-binary-link-not-an-ipa','wrong proof stage')
        check(proof.get('link_map_sha256')==digest(args.link_map),'link proof identity mismatch')
        rows=exact_app_rows(args.app,proof)
        data(t,'result.json',jsonbytes({'schema':'cs-encrypted-native-link-result-v1','status':'linked-device-binary-only','proof_sha256':digest(args.proof)}))
        entry(t,'link-proof.json',args.proof);entry(t,'link-map.txt',args.link_map)
        for row in rows:entry(t,'app/'+proof['app_name']+'/'+row['path'],args.app/row['path'],row['mode'])

if __name__=='__main__':
    p=argparse.ArgumentParser();p.add_argument('--status',choices=['link-failed','linked-device-binary-only','proof-pending-device-binary-only'],required=True)
    for n in ('diagnostics','app','proof','link-map','archive','binding','build-marker','binary-marker'):p.add_argument('--'+n,type=pathlib.Path)
    p.add_argument('--bundle-id');p.add_argument('--minimum',default='15.0')
    try:result(p.parse_args(),sys.stdout.buffer)
    except (OSError,ValueError,TypeError,KeyError,AttributeError,tarfile.TarError,json.JSONDecodeError):sys.exit('Encrypted link-result packing failed.')

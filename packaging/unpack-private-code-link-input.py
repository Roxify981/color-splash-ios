#!/usr/bin/env python3
"""Read an authenticated-decoder pipe; accept ONLY exact AOT + 11 hook files + V2 binding."""
import hashlib,json,os,pathlib,stat,sys,tarfile
HOOKS=('CSNativeSettingsGuest.cpp','CSNativeSettingsGuest.hpp','CSNativeSettingsDialog.h','CSNativeSettingsDialogModel.hpp','hooks_cs_ios_native_settings.txt','native_settings_site_receipt.json','CSNativeTutorialGuest.cpp','CSNativeTutorialGuest.hpp','hooks_cs_ios_tutorial_prompts.txt','tutorial_site_receipt.json','battle-marks-native-settings-and-prompts.patch')
WANTED={'title.a':100<<20,'binding.json':256<<10,**{'native-hooks/'+h:1<<20 for h in HOOKS}}

def run(out,stream):
    out.mkdir(mode=0o700,exist_ok=False);(out/'native-hooks').mkdir(mode=0o700)
    seen={}
    with tarfile.open(fileobj=stream,mode='r|gz') as tar:
        for m in tar:
            if m.name not in WANTED or m.name in seen or not m.isfile() or not 0<m.size<=WANTED[m.name]:
                raise ValueError('unexpected encrypted code-link member')
            path=out/m.name; f=tar.extractfile(m); h=hashlib.sha256(); count=0
            if f is None:raise ValueError('missing encrypted code-link member')
            fd=os.open(path,os.O_WRONLY|os.O_CREAT|os.O_EXCL,0o600)
            with os.fdopen(fd,'wb') as dest:
                for data in iter(lambda:f.read(1<<20),b''):
                    dest.write(data);h.update(data);count+=len(data)
                dest.flush();os.fsync(dest.fileno())
            if count!=m.size:raise ValueError('code-link member length mismatch')
            seen[m.name]=h.hexdigest()
    # The calling shell also checks the authenticated age pipe's exit code;
    # drain the stream so late authentication/final-frame errors cannot hide.
    while stream.read(1<<20):pass
    if set(seen)!=set(WANTED):raise ValueError('incomplete code-link member set')
    b=json.loads((out/'binding.json').read_text())
    if b.get('schema')!='cs-private-binary-link-v1' or b.get('stage')!='binary-link-only-not-an-ipa':
        raise ValueError('unexpected binding schema')
    if b.get('archive_sha256')!=seen['title.a'] or b.get('private_hook_files')!={n:seen['native-hooks/'+n] for n in HOOKS}:
        raise ValueError('bound private inputs differ')
    if b.get('coverage')!={'functions':27673,'imports':445,'function_imports':435,'data_imports':10,'modules':156,'site_reference_count':13,'unhandled':0}:
        raise ValueError('unexpected verified native coverage')
    return seen

if __name__=='__main__':
    if len(sys.argv)!=2:sys.exit('usage: unpack-private-code-link-input.py FRESH_PRIVATE_DIR < authenticated.tar.gz')
    try:run(pathlib.Path(sys.argv[1]),sys.stdin.buffer)
    except (OSError,ValueError,TypeError,KeyError,tarfile.TarError,json.JSONDecodeError):sys.exit('Private code-link bundle verification failed.')

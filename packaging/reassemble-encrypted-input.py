#!/usr/bin/env python3
"""Reassemble only a fixed authenticated-ciphertext transport tree; no decryption."""
import argparse, hashlib, json, os, pathlib, re, stat, sys, tempfile

NAME='encrypted-code-link-input-v2.tar.gz.age'
SCHEMA='cs-authenticated-ciphertext-chunks-v1'
CHUNK=512*1024
LIMIT=100*1024*1024
HEX64=re.compile(r'^[0-9a-f]{64}$')
HEX40=re.compile(r'^[0-9a-f]{40}$')

def require(ok,message):
    if not ok: raise ValueError(message)

def distinct_keys(pairs):
    result={}
    for k,v in pairs:
        require(k not in result,'duplicate manifest field')
        result[k]=v
    return result

def ordinary_size(p):
    st=p.lstat()
    require(stat.S_ISREG(st.st_mode) and st.st_nlink==1,'nonordinary ciphertext tree entry')
    return st.st_size

def run(root,out,expected_size,expected_digest):
    require(type(expected_size) is int and 0<expected_size<=LIMIT and bool(HEX64.fullmatch(expected_digest)),'invalid expected ciphertext identity')
    require(root.is_dir() and not root.is_symlink(),'missing ordinary ciphertext input directory')
    require(out.name==NAME and not out.exists() and not out.is_symlink() and out.parent.is_dir() and not out.parent.is_symlink(),'fresh fixed private scratch output required')
    require(not out.parent.resolve().is_relative_to(root.resolve()),'output cannot be in ciphertext tree')
    mf=root/'manifest.json'
    require(0<ordinary_size(mf)<=65536,'invalid ciphertext manifest length')
    with mf.open(encoding='utf-8') as f: m=json.load(f,object_pairs_hook=distinct_keys)
    require(type(m) is dict and set(m)=={'schema','ciphertext_file','chunk_size','bytes','sha256','chunks'},'invalid manifest fields')
    require(m['schema']==SCHEMA and m['ciphertext_file']==NAME and type(m['chunk_size']) is int and m['chunk_size']==CHUNK and type(m['bytes']) is int and m['bytes']==expected_size and m['sha256']==expected_digest,'manifest does not match expected ciphertext')
    total_chunks=(expected_size+CHUNK-1)//CHUNK
    require(type(m['chunks']) is list and len(m['chunks'])==total_chunks,'incorrect ciphertext chunk count')
    expected={'manifest.json',*(f'part-{i:04d}.agechunk' for i in range(total_chunks))}
    require({p.name for p in root.iterdir()}==expected,'unexpected ciphertext directory entry')
    full=hashlib.sha256();total=0;tmp=None
    try:
        with tempfile.NamedTemporaryFile(dir=out.parent,prefix='.encrypted-assembly-',delete=False) as dst:
            tmp=pathlib.Path(dst.name)
            os.fchmod(dst.fileno(),0o600)
            for i,row in enumerate(m['chunks']):
                n=f'part-{i:04d}.agechunk';length=min(CHUNK,expected_size-total)
                require(type(row) is dict and set(row)=={'name','bytes','sha256','git_blob_sha1'} and row['name']==n and type(row['bytes']) is int and row['bytes']==length and isinstance(row['sha256'],str) and HEX64.fullmatch(row['sha256']) and isinstance(row['git_blob_sha1'],str) and HEX40.fullmatch(row['git_blob_sha1']),'invalid ordered ciphertext chunk manifest')
                path=root/n
                require(ordinary_size(path)==length,'incorrect ciphertext chunk length')
                chunk=path.read_bytes()
                require(len(chunk)==length and hashlib.sha256(chunk).hexdigest()==row['sha256'] and hashlib.sha1(f'blob {length}\0'.encode()+chunk).hexdigest()==row['git_blob_sha1'],'ciphertext chunk digest mismatch')
                dst.write(chunk);full.update(chunk);total+=len(chunk)
            require(total==expected_size and full.hexdigest()==expected_digest,'assembled ciphertext identity mismatch')
            dst.flush();os.fsync(dst.fileno())
        os.link(tmp,out)  # atomic fresh creation; never overwrite a previous input
    finally:
        if tmp is not None:tmp.unlink(missing_ok=True)
    return total_chunks,total

if __name__=='__main__':
    p=argparse.ArgumentParser(description=__doc__)
    p.add_argument('root',type=pathlib.Path);p.add_argument('output',type=pathlib.Path)
    p.add_argument('--expected-size',type=int,required=True);p.add_argument('--expected-sha256',required=True)
    a=p.parse_args()
    try:
        n,size=run(a.root,a.output,a.expected_size,a.expected_sha256)
        print(f'Verified authenticated-ciphertext identity: {n} chunks, {size} bytes')
    except (OSError,ValueError,TypeError,UnicodeError) as e:
        sys.exit(f'Ciphertext reassembly failed: {e}')

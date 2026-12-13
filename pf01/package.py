#!/usr/bin/env python3
"""Build/verify one standalone AdrenoTools ZIP from EXP21 and the PF01 library."""
import argparse
import hashlib
import json
from pathlib import Path
import subprocess as sp
import tempfile
from zipfile import ZipFile, ZipInfo, ZIP_DEFLATED

ROOT = Path(__file__).resolve().parent
REFERENCE = ROOT.parent / 'recovery/archives/RE-Turnip-A725-EXP21-Gameplay-Compatibility.zip'
OUT = ROOT / 'artifacts/RE-Turnip-A725-EXP21-PF01.zip'
NAME = 'vulkan.ad07XX.so'
ORIGINAL = '096707e98bf2222006595df587fb2b867e44227cfef0f0432edd127b100d791c'
CANDIDATE = 'fa7fc772b9752bef099a56016269e1fdfb417d03ac26c26f9e91246de612b53a'
BUILD = '387d8dab9cb7154881169b7b748f703003b6b5f9'

def sha(b):
    return hashlib.sha256(b).hexdigest()

def require(ok, what):
    if not ok:
        raise SystemExit('FAILED: '+what)

def abi(binary):
    with tempfile.NamedTemporaryFile() as f:
        f.write(binary)
        f.flush()
        run=lambda *args: sp.check_output(['readelf', '-W', *args, f.name],text=True)
        h=run('-h')
        require('AArch64' in h and 'ELF64' in h and 'DYN ' in h, 'ELF type')
        require(any(line.endswith(' HMI') and 'GLOBAL' in line for line in run('--dyn-syms').splitlines()), 'HAL export')
        tags=sorted(line.split('[')[1].split(']')[0] for line in run('-d').splitlines()
                    if '(NEEDED)' in line or '(SONAME)' in line)
        build=run('-n').split('Build ID: ')[1].split()[0]
        return tags,build

def main():
    p=argparse.ArgumentParser()
    x=p.add_mutually_exclusive_group(required=True)
    x.add_argument('--verify',action='store_true')
    x.add_argument('--library',type=Path)
    p.add_argument('--out',type=Path,default=OUT)
    args=p.parse_args()
    with ZipFile(REFERENCE) as z:
        ref=z.read(NAME)
        meta=json.loads(z.read('meta.json'))
    require(sha(ref)==ORIGINAL and meta['libraryName']==NAME, 'pristine EXP21')
    meta.update(name='RE-Turnip A725 EXP21-PF01',packageVersion='213',
                description='Original EXP21 + Mesa 9c707da5 only. Disable descriptor prefetch in non-fragment shaders on a7xx gen1. No global fullsync.')
    if args.library:
        lib=args.library.read_bytes()
        require(sha(lib)==CANDIDATE, 'unexpected backport build')
        with ZipFile(args.out,'x') as z:
            for name,bits,mode in [(NAME,lib,0o100755),('meta.json',(json.dumps(meta,indent=2)+'\n').encode(),0o100644)]:
                zi=ZipInfo(name, (2026,12,13,0,0,0))
                zi.create_system=3
                zi.external_attr=mode<<16
                z.writestr(zi,bits,compress_type=ZIP_DEFLATED,compresslevel=9)
    with ZipFile(args.out) as z:
        require(sorted(z.namelist())==sorted([NAME,'meta.json']) and z.testzip() is None, 'ZIP entries or CRC')
        require(json.loads(z.read('meta.json'))==meta, 'AdrenoTools metadata')
        lib=z.read(NAME)
    require(sha(lib)==CANDIDATE, 'library digest')
    a,b=abi(ref),abi(lib)
    require(a[0]==b[0] and b[1]==BUILD and a[1]!=b[1], 'dependencies or build identity')
    print('ZIP',sha(args.out.read_bytes()),args.out.stat().st_size)
    print('ELF',sha(lib),len(lib),'GNU Build ID',b[1])

if __name__=='__main__':
    main()

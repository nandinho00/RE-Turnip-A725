#!/usr/bin/env python3
"""Produce JSON metadata from locally owned Vulkan SPIR-V captures; no upload.

Usage: python3 audit.py FILE_OR_DIRECTORY [...] > shader-inventory.json
Requires spirv-dis. For this project, a 64-bit R4-lowerable operation is not
proof that the driver enabled the app profile or that the game runs.
"""
from collections import Counter
import argparse
import json
from pathlib import Path
import subprocess

CULL = {
    (0x72b19b7ccb4537af,35828), (0xc3a19dfe26c7ce53,48748),
    (0xc9c9fb00194d9022,35932), (0xd9b38bbe88d605b4,38368), (0xe0b78cd853a9e3f2,36520),
}


def disassemble(path, dis):
    return subprocess.check_output([dis, '--raw-id', str(path)], text=True)


def audit(path, dis):
    data = path.read_bytes()
    h = 0xcbf29ce484222325
    for b in data:
        h = ((h * 0x100000001b3) ^ b) & 0xffffffffffffffff
    text = disassemble(path, dis)
    # The tool writes full-line comments; do not split quoted names on ';'.
    instructions = [line.split() for line in text.splitlines()
                    if line.strip() and not line.lstrip().startswith(';')]
    defs = {row[0]:row[2:] for row in instructions if len(row)>2 and row[1]=='='}
    refs = Counter(tok for row in instructions if row[0] not in ('OpName','OpMemberName')
                   for tok in row if tok.startswith('%'))
    entries = [{'stage':l[1], 'name':l[3].strip('"')} for l in instructions if l[0]=='OpEntryPoint']
    stages = {e['stage'] for e in entries}

    def constant(i):
        d = defs.get(i, [])
        return int(d[2], 0) if len(d)==3 and d[0]=='OpConstant' else i

    atomics, unknown = [], []
    for row in instructions:
        result = len(row)>3 and row[1]=='='
        op = row[2] if result else row[0]
        if not op.startswith('OpAtomic'):
            continue
        args = row[4:] if result else row[1:]
        if len(args)<3:
            unknown.append(op)
            continue
        operand = defs.get(args[0], [])
        ptr = defs.get(operand[1], []) if len(operand)>1 else []
        if len(ptr)!=3 or ptr[0]!='OpTypePointer':
            unknown.append(op)
            continue
        storage, scalar = ptr[1:]
        desc = defs.get(scalar, [])
        if len(desc)<2 or desc[0] not in ('OpTypeInt','OpTypeFloat') or desc[1]!='64':
            continue
        # SSBO-style SPIR-V is a necessary condition; backend lowering may
        # instead get a raw global access or an unsupported addressing form.
        candidate = (op=='OpAtomicUMax' and storage in ('StorageBuffer','Uniform')
                     and stages and stages.issubset({'GLCompute','Fragment'}))
        atomics.append({'op':op,'type':' '.join(desc),'storage':storage,
                        'scope':constant(args[1]),'semantics':constant(args[2]),
                        'return_used':(refs[row[0]]>1 if result else None),
                        'r4_candidate':bool(candidate)})
    return {'file':path.name,'bytes':len(data),'fnv1':f'{h:016x}',
            'entrypoints':entries,'int64_atomics':atomics,
            'unresolved_atomic_pointer_ops':unknown,'matches_r4_cull_table':(h,len(data)) in CULL}


def main():
    ap = argparse.ArgumentParser(description=__doc__)
    ap.add_argument('inputs', type=Path, nargs='+')
    ap.add_argument('--spirv-dis', default='spirv-dis')
    args = ap.parse_args()
    paths = sorted({p for x in args.inputs for p in (x.rglob('*.spv') if x.is_dir() else [x])})
    if not paths:
        ap.error('no SPIR-V files')
    print(json.dumps([audit(p,args.spirv_dis) for p in paths], indent=2))


if __name__ == '__main__':
    main()

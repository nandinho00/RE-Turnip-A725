#!/usr/bin/env python3
'''Inventory 64-bit atomic instructions in private local SPIR-V captures.'''
import collections
import pathlib
import subprocess
import sys

counts = collections.Counter()
if len(sys.argv) < 2:
    sys.exit('Usage: python3 audit_spirv.py CAPTURE.spv [...]')

for raw_path in sys.argv[1:]:
    path = pathlib.Path(raw_path)
    subprocess.run(['spirv-val', '--target-env', 'vulkan1.3', path], check=True)
    dis = subprocess.check_output(['spirv-dis', '--raw-id', path], text=True)
    # Tokens beginning with % are exact IDs, not substring matches.
    instructions = [ln.split(';', 1)[0].split() for ln in dis.splitlines()]
    instructions = [ln for ln in instructions if ln]
    defs = {ln[0]: ln[2:] for ln in instructions if len(ln) > 2 and ln[1] == '='}
    refs = collections.Counter(token for ln in instructions if ln[0] != 'OpName' for token in ln if token.startswith('%'))
    stages = ','.join(ln[1] for ln in instructions if ln[0] == 'OpEntryPoint')

    def value(token):
        parts = defs.get(token, ())
        return parts[2] if parts and parts[0] == 'OpConstant' else token

    for ln in instructions:
        result = len(ln) > 2 and ln[1] == '='
        op = ln[2] if result else ln[0]
        if not op.startswith('OpAtomic'):
            continue
        ptr, scope, sem, *args = ln[4:] if result else ln[1:]
        ptr_type = defs[defs[ptr][1]]
        if ptr_type[0] != 'OpTypePointer':
            sys.exit(f'Unexpected pointer type for {op}: {ptr_type}')
        storage, type_id = ptr_type[1:]
        type_desc = defs[type_id]
        if type_desc[:2] not in (['OpTypeInt', '64'], ['OpTypeFloat', '64']):
            continue
        used = refs[ln[0]] > 1 if result else False
        info = stages, op, storage, value(scope), value(sem), used
        counts[info] += 1
        print(f'{path.name}: {stages} {op} {storage} Scope={value(scope)} Semantics={value(sem)} ResultUsed={used}')
print('TOTAL:', sum(counts.values()), dict(counts))

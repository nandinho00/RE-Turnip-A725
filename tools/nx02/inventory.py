"""Bounded static report for the two captured R09 modules and decoded logs."""
import collections
import hashlib
import json
import pathlib
import re
import subprocess
import sys

CAPTURES = {
    'd4a17001fc5d0f80': 'c91430f1a1d2aa10d1a734559eb29080da92a8cffb4e7f5517f8d8fbd1078ce2',
    'b677d48c0873c782': '289c85f64cb33b2176925033c99622540f741b0dce79ae21e9c7ca06119b1f6e',
}


def inspect(path, digest):
    if hashlib.sha256(path.read_bytes()).hexdigest() != digest:
        raise ValueError('Different module, review the pointer patterns before reuse')
    subprocess.run(['spirv-val', '--target-env', 'vulkan1.3', path], check=True)
    lines = subprocess.check_output(['spirv-dis', path], text=True).splitlines()
    rows = [s.split() for s in lines if s.strip() and not s.startswith(';')]
    defs = {r[0]: r[2:] for r in rows if r[1:2] == ['=']}
    decorations = {(r[1], r[2]): r[3] for r in rows if r[0] == 'OpDecorate' and len(r) == 4}
    members = {(r[1], r[2]): r[4] for r in rows if r[0] == 'OpMemberDecorate' and r[3] == 'Offset'}

    def const(v):
        d = defs[v]
        return int(d[2]) if d[0] == 'OpConstant' else None

    def chain(v):
        indices = []
        while defs[v][0] in ('OpAccessChain', 'OpInBoundsAccessChain'):
            _, _, v, *idx = defs[v]
            indices = idx + indices
        if defs[v][0] != 'OpVariable':
            raise ValueError(v)
        return v, indices

    counts = collections.Counter()
    ring = collections.defaultdict(collections.Counter)
    widths = collections.Counter()
    for row in rows:
        r = row[2:] if row[1:2] == ['='] else row
        op = r[0]
        if op not in ('OpLoad', 'OpStore') and not op.startswith('OpAtomic'):
            continue
        ptr = r[1] if op == 'OpStore' else r[2]
        base, idx = chain(ptr)
        storage = defs[base][2]
        if storage not in ('Workgroup', 'StorageBuffer'):
            continue
        ty = defs[defs[ptr][1]][2]
        counts[f'{storage} {op} {ty}'] += 1
        if storage != 'StorageBuffer':
            continue
        element_type = defs[defs[base][1]][2]
        block = defs[element_type][1]
        stride = decorations[defs[block][1], 'ArrayStride']
        widths[stride] += 1
        if op != 'OpAtomicCompareExchange':
            continue
        handle, member, slot = idx
        root, fields = chain(defs[handle][2])
        pc = defs[defs[root][1]][2]
        key = (decorations[base, 'DescriptorSet'], decorations[base, 'Binding'],
               members[pc, str(const(fields[0]))], stride)
        if key != ('2', '0', '8', '4') or const(member) != 0 or members[block, '0'] != '0':
            raise ValueError(key)
        ring[handle]['cas'] += 1
    handle, = ring
    if ring[handle].pop('cas') != 2:
        raise ValueError('unexpected CAS count')
    for r in defs.values():
        if not r[0].startswith('OpAtomic'):
            continue
        _, idx = chain(r[2])
        if not idx or idx[0] != handle:
            continue
        if [const(v) for v in r[3:5]] != [5, 0]:
            raise ValueError(r)
        word = const(idx[-1])
        if word is None:
            shr = defs[idx[-1]]
            mask = defs[shr[2]]
            shl = defs[mask[2]]
            if (shr[0], const(shr[3]), mask[0], const(mask[3]), shl[0], const(shl[3])) != (
                    'OpShiftRightLogical', 2, 'OpBitwiseAnd', 2044, 'OpShiftLeftLogical', 2):
                raise ValueError(shr)
            word = '0..511'
        ring[handle][f'{word} {r[0]}'] += 1
    return dict(operations=counts, ssbo_stride_bytes=widths, queue=ring[handle],
                loops=sum(r[0] == 'OpLoopMerge' for r in rows))


def logs(vkd, wine):
    stats = collections.Counter()
    names = set()
    with vkd.open(errors='replace') as f:
        for n, s in enumerate(f, 1):
            if re.search(r'\bvr\s*(?:=\s*)?-4\b', s):
                stats.setdefault('first_device_loss_line', n)
                stats['loss_lines'] += 1
            m = re.search(r'suspect VKD3D_RE9_SKIP_SUSPECT(2?) dispatch .*skip=([01])', s)
            if m:
                phase = 'after' if stats['loss_lines'] else 'before'
                stats[f'{phase} suspect{m[1] or "1"} skip={m[2]}'] += 1
            if 'Dumping blob to ' in s:
                stats['dump_attempts'] += 1
                names.add(s.split('Dumping blob to ', 1)[1].strip())
    stats['unique_dump_paths'] = len(names)
    with wine.open(errors='replace') as f:
        for n, s in enumerate(f, 1):
            for pattern in ['incorrect mode flag: x', 'mmap() error Out of memory', 'Scudo ERROR: internal map failure']:
                if pattern in s:
                    stats[pattern] += 1
    return stats


if __name__ == '__main__':
    folder, vkd, wine = map(pathlib.Path, sys.argv[1:])
    report = {h: inspect(folder / (h + '.spv'), sha) for h, sha in CAPTURES.items()}
    report['logs'] = logs(vkd, wine)
    print(json.dumps(report, indent=2, sort_keys=True))

"""Offline EXP21 R09 check. Never load or execute a captured shader."""
import argparse
import collections
import hashlib
import json
import pathlib
import re
import subprocess

TARGETS = {"d4a17001fc5d0f80": "PersistentShadowClusterCulling",
           "b677d48c0873c782": "PersistentClusterCulling"}


def fnv(blob):
    h = 0xcbf29ce484222325
    for byte in blob:
        h = (h * 0x100000001b3 ^ byte) & 0xffffffffffffffff
    return f"{h:016x}"


def check(text):
    rows = [s.split() for s in text.splitlines() if s.strip()]
    sizes = [r[3:] for r in rows if r[:1] == ["OpExecutionMode"] and r[2] == "LocalSize"]
    if sizes != [["32", "1", "1"]] or sum(r[:2] == ["OpEntryPoint", "GLCompute"] for r in rows) != 1:
        raise ValueError("unexpected execution mode")
    builtin = {r[1] for r in rows if r[:1] == ["OpDecorate"] and r[2:] == ["BuiltIn", "SubgroupSize"]}
    constants = {r[0]: r[4] for r in rows if r[2:3] == ["OpConstant"]}
    glsl = {r[0] for r in rows if r[2:] == ["OpExtInstImport", '"GLSL.std.450"']}
    loads = [r[0] for r in rows if r[2:3] == ["OpLoad"] and r[4] in builtin]
    def clamped(r, value):
        return (len(r) == 8 and r[2] == "OpExtInst" and r[4] in glsl and r[5] == "UMin"
                and value in r[6:] and any(constants.get(v) == "32" for v in r[6:]))
    unproven = []
    for v in loads:
        users = [r for r in rows if v in r and r[0] != v and r[0] not in ("OpName", "OpDecorate")]
        if not users or not all(clamped(r, v) for r in users):
            unproven.append(v)
    groups = collections.Counter(tok[17:] for r in rows for tok in r if tok.startswith("OpGroupNonUniform"))
    barriers = collections.Counter(tuple(constants.get(v, "?") for v in r[1:])
                                   for r in rows if r[0] == "OpControlBarrier")
    return dict(loads=len(loads), unproven=unproven, groups=groups,
                barriers={"/".join(k): n for k, n in barriers.items()},
                all_direct_clamps=bool(loads) and not unproven)


def main():
    p = argparse.ArgumentParser()
    p.add_argument("capture", type=pathlib.Path)
    p.add_argument("--log", type=pathlib.Path)
    a = p.parse_args()
    for h, name in TARGETS.items():
        dx, sp = [a.capture / (h + ext) for ext in (".dxil", ".spv")]
        dump = subprocess.check_output(["dxc", "-dumpbin", dx], text=True)
        if (fnv(dx.read_bytes()) != h or not re.search(r"EntryFunctionName:\s*" + name + r"\b", dump)
                or "NumThreads=(32,1,1)" not in dump):
            raise ValueError(f"DXIL mismatch {h}")
        subprocess.run(["spirv-val", "--target-env", "vulkan1.3", sp], check=True)
        report = check(subprocess.check_output(["spirv-dis", "--raw-id", sp], text=True))
        print(json.dumps(dict(hash=h, entry=name, spv_sha256=hashlib.sha256(sp.read_bytes()).hexdigest(),
                              **report), sort_keys=True))
    if a.log:
        # Count repeated events in one pass, independent of log length.
        counts = collections.Counter()
        with a.log.open(errors="replace") as f:
            for line in f:
                if "RE9-A725 R09:" not in line:
                    continue
                event = re.search(r"suspect VKD3D_RE9_SKIP_SUSPECT(2?) dispatch .*skip=([01])", line)
                if event:
                    counts["suspect" + (event[1] or "1") + " skip=" + event[2]] += 1
                for h in TARGETS:
                    if "pipeline final hash=" + h in line:
                        counts[h + (" requested64" if "override=1 wave=64." in line else " other")] += 1
        print(json.dumps(counts, sort_keys=True))


if __name__ == "__main__":
    main()

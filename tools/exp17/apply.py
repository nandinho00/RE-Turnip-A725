#!/usr/bin/env python3
"""Apply two narrowly scoped QSA SPIR-V repairs while keeping EXP16 tracing."""
from pathlib import Path
import runpy
import sys

here = Path(__file__).resolve().parent
mesa = Path(sys.argv[1]).resolve()
runpy.run_path(str(here.parent / "exp16/apply.py"))
root = mesa / "src/freedreno/vulkan"
path = root / "tu_re9_visibility.cc"
source = path.read_text().replace("EXP16 ACTIVE", "EXP17 ACTIVE").replace("RE9EXP16", "RE9EXP17")
(root / "tu_qsa_suspect_repair.h").write_bytes((here / "qsa_suspect_repair.h").read_bytes())
source = '#include "tu_qsa_suspect_repair.h"\n' + source

def replace(old, new):
    global source
    assert source.count(old) == 1, old
    source = source.replace(old, new)

replace("    if (!repair_qsa_visibility(in->pCode,in->codeSize,words)) return false;", """    const bool suspect=repair_qsa_suspect(in->pCode,in->codeSize,words);
    if (!suspect && !repair_qsa_visibility(in->pCode,in->codeSize,words)) return false;""")
replace("""    static std::atomic<bool> reported{false};
    if (!reported.exchange(true,std::memory_order_relaxed))
        __android_log_print(ANDROID_LOG_INFO,"RE9EXP17",
                            "shader-repaired dxil=07e43d096e42a457 spv=a364b03f109a0ac2 nonuniform=14 dead_atomic_load=removed");""",
        """    static std::atomic<bool> reported[2]{};
    if (!reported[suspect].exchange(true,std::memory_order_relaxed))
        __android_log_print(ANDROID_LOG_INFO,"RE9EXP17",
                            "shader-repaired dxil=%s spv=%s nonuniform=%u dead_atomic_load=removed",
                            suspect?"75815e8c51168802":"07e43d096e42a457",
                            suspect?"9491a5106b7f9d48":"a364b03f109a0ac2",
                            suspect?22u:14u);""")
# Both modules select their visibility descriptor via push-constant DWORD 2.
replace("if (t.hash==UINT64_C(0xa364b03f109a0ac2) && compute)",
        "if ((t.hash==UINT64_C(0xa364b03f109a0ac2) || t.hash==suspect_shader) && compute)")
replace("""        static unsigned binding_logs;
        if (binding_logs<24) {
            ++binding_logs;""", """        static unsigned binding_logs[2]{};
        auto &logged=binding_logs[t.hash==suspect_shader];
        if (logged<24) {
            ++logged;""")
replace('log("producer-uav-binding cmd=%" PRIx64', 'log("producer-uav-binding spv=%" PRIx64 " cmd=%" PRIx64')
replace("key(cb),op,slot,r.memory,r.offset,r.size,r.address);",
        "t.hash,key(cb),op,slot,r.memory,r.offset,r.size,r.address);")
path.write_text(source)

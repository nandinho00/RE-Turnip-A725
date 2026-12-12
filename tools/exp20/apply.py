#!/usr/bin/env python3
"""Remove the IR-dependent post-compilation disassembly from EXP19."""
from pathlib import Path
import runpy
import sys

here=Path(__file__).resolve().parent
mesa=Path(sys.argv[1]).resolve()
runpy.run_path(str(here.parent/"exp19/apply.py"))
root=mesa/"src/freedreno/vulkan"

path=root/"tu_pipeline.cc"
src=path.read_text()
base=src.index("   tu_append_executable(&pipeline->base, v, nir_initial_disasm);")
start=src.index("   if (re9_audit)",base)
end=src.index("   pipeline->instrlen = v->instrlen;",start)
assert "ir3_shader_disasm" in src[start:end]
src=src[:start]+(here/"ir3_binary.inc").read_text()+src[end:]
src=src.replace('"RE9EXP19"','"RE9EXP20"')
includes='#include "freedreno/isa/ir3-isa.h"\n#include "isa/isa.h"\n'
if includes not in src:
    src=src.replace("#include <atomic>\n","#include <atomic>\n"+includes)
path.write_text(src)

path=root/"tu_re9_visibility.cc"
src=path.read_text().replace("EXP19 ACTIVE","EXP20 ACTIVE").replace("RE9EXP19","RE9EXP20")
old="""    auto r=next(d,cache,n,modules.empty()?i:pipelines_fixed.data(),a,o);
    if (r==VK_SUCCESS) { LOCK; for (uint32_t j=0;j<n;j++) if (o[j]) if (auto t=stage(i[j].stage)) save(pipelines,key(o[j]),t); }
    return r;"""
assert src.count(old)==1
src=src.replace(old,"""    auto r=next(d,cache,n,modules.empty()?i:pipelines_fixed.data(),a,o);
    {
        LOCK;
        static unsigned returns=0;
        for (uint32_t j=0;j<n;j++) {
            auto t=stage(i[j].stage);
            if (!t) continue;
            if (r==VK_SUCCESS && o[j]) save(pipelines,key(o[j]),t);
            if (t->hash==suspect_shader && returns<24) {
                ++returns;
                __android_log_print(ANDROID_LOG_INFO,"RE9EXP20",
                    "pipeline-native-return original=%016" PRIx64 " result=%d index=%u count=%u",
                    t->hash,int(r),j,n);
            }
        }
    }
    return r;""")
path.write_text(src)

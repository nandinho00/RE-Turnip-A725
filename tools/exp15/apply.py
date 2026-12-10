#!/usr/bin/env python3
import runpy
import sys
from pathlib import Path

here = Path(__file__).resolve().parent
mesa = Path(sys.argv[1]).resolve()
runpy.run_path(str(here.parent / "exp14/apply.py"))
root = mesa / "src/freedreno/vulkan"
path = root / "tu_re9_visibility.cc"
source = path.read_text().replace("EXP14 ACTIVE", "EXP15 ACTIVE").replace("RE9EXP14", "RE9EXP15")
(root / "tu_qsa_visibility_repair.h").write_bytes((here / "qsa_repair.h").read_bytes())
source = '#include "tu_qsa_visibility_repair.h"\n' + source

def replace(old, new):
    global source
    assert source.count(old) == 1, old
    source = source.replace(old, new)

replace("VKFN(VkResult, CreateShaderModule,", """static bool repair_visibility_module(const VkShaderModuleCreateInfo *in,
                                     VkShaderModuleCreateInfo &out,
                                     std::vector<uint32_t> &words)
{
    if (!repair_qsa_visibility(in->pCode,in->codeSize,words)) return false;
    out=*in;
    out.pCode=words.data();
    out.codeSize=words.size()*sizeof(uint32_t);
    static std::atomic<bool> reported{false};
    if (!reported.exchange(true,std::memory_order_relaxed))
        __android_log_print(ANDROID_LOG_INFO,"RE9EXP15",
                            "shader-repaired dxil=07e43d096e42a457 spv=a364b03f109a0ac2 nonuniform=14 dead_atomic_load=removed");
    return true;
}

VKFN(VkResult, CreateShaderModule,""")
replace("    auto r=next(d,i,a,o);\n    if (r==VK_SUCCESS) {\n        LOCK;\n        if (auto t=target(i))",
        """    VkShaderModuleCreateInfo fixed{};
    std::vector<uint32_t> words;
    auto r=next(d,repair_visibility_module(i,fixed,words)?&fixed:i,a,o);
    if (r==VK_SUCCESS) {
        LOCK;
        if (auto t=target(i))""")
replace("    next(d,info,out);\n    LOCK;\n    remember_identifier(out,target(info));",
        """    VkShaderModuleCreateInfo fixed{};
    std::vector<uint32_t> words;
    next(d,repair_visibility_module(info,fixed,words)?&fixed:info,out);
    LOCK;
    remember_identifier(out,target(info));""")
replace("    NEXT(CreateComputePipelines,d);\n    auto r=next(d,cache,n,i,a,o);",
        """    NEXT(CreateComputePipelines,d);
    struct InlineModule { VkShaderModuleCreateInfo info; std::vector<uint32_t> words; };
    std::vector<VkComputePipelineCreateInfo> pipelines_fixed;
    std::vector<InlineModule> modules;
    for (uint32_t j=0;j<n;j++) {
        auto stage=static_cast<const VkBaseInStructure *>(i[j].stage.pNext);
        if (i[j].stage.module || !stage || stage->sType!=VK_STRUCTURE_TYPE_SHADER_MODULE_CREATE_INFO)
            continue;
        InlineModule fixed{};
        if (!repair_visibility_module(reinterpret_cast<const VkShaderModuleCreateInfo *>(stage),
                                      fixed.info,fixed.words))
            continue;
        if (modules.empty()) {
            pipelines_fixed.assign(i,i+n);
            modules.resize(n);
        }
        modules[j]=std::move(fixed);
        pipelines_fixed[j].stage.pNext=&modules[j].info;
    }
    auto r=next(d,cache,n,modules.empty()?i:pipelines_fixed.data(),a,o);""")
replace("    const bool reader=t.hash==targets[4].hash || t.hash==targets[5].hash;", """    if (t.hash==UINT64_C(0xa364b03f109a0ac2) && compute) {
        static unsigned binding_logs;
        if (binding_logs<24) {
            ++binding_logs;
            const uint32_t slot=words[2];
            View view{};
            Region r{};
            if ((mask & (1u<<2)) && descriptor_slot(cb,c,true,slot,&view)) r=region_of(view);
            log("producer-uav-binding cmd=%" PRIx64 " op=%s slot=%u memory=%" PRIx64
                " offset=%" PRIu64 " size=%" PRIu64 " address=%" PRIx64,
                key(cb),op,slot,r.memory,r.offset,r.size,r.address);
        }
    }
    const bool reader=t.hash==targets[4].hash || t.hash==targets[5].hash;""")
path.write_text(source)

#!/usr/bin/env python3
import runpy
import sys
from pathlib import Path

here=Path(__file__).resolve().parent
mesa=Path(sys.argv[1]).resolve()
runpy.run_path(str(here.parent/"exp12/apply.py"))
root=mesa/"src/freedreno/vulkan"
path=root/"tu_re9_visibility.cc"
src=path.read_text().replace("RE9EXP12","RE9EXP13").replace("EXP12 ACTIVE","EXP13 ACTIVE")
src='''#include <cstdlib>
#ifdef __ANDROID__
#include <sys/system_properties.h>
#endif
#include "tu_queue.h"
'''+src
src=src.replace("VKAPI_ATTR static void VKAPI_CALL trace_destroy",
                "static void release_snapshots(tu_device *device);\n\nVKAPI_ATTR static void VKAPI_CALL trace_destroy")
src=src.replace("        originals.erase(i);", "        release_snapshots(tu_device_from_handle(h));\n        originals.erase(i);")
src=src.replace("    bool matched{};", "    bool matched{};\n    unsigned snapshot{};")
pos=src.index("static void work(")
src=src[:pos]+(here/"readback.inc").read_text()+"\n"+src[pos:]
at=src.index("static const Target *target(")
src=src[:at]+(here/"producers.inc").read_text()+"\n"+src[at:]
src=src.replace("    if (!indices.count) return nullptr;", """    auto meta=producer_info(info);
    if (!indices.count && !meta.dxil && !meta.physical_write && !meta.atomic64) return nullptr;
    if (meta.dxil || meta.physical_write || meta.atomic64)
        producers.emplace(h,meta);""")
a=src.index("static void work(")
b=src.index("#define VKFN",a)
work=src[a:b].replace("static void work(", "static bool work(")
work=work.replace("if (state==commands.end()) return;", "if (state==commands.end()) return false;")
work=work.replace("if (p==pipelines.end()) return;", "if (p==pipelines.end()) return false;")
work=work.replace("if (writer_logs>=480 && reader_logs>=160) return;", "")
work=work.replace("    const auto &t=*p->second;", """    const auto &t=*p->second;
    auto producer=producers.find(t.hash);
    if (producer!=producers.end() && !producer->second.emitted) {
        auto &meta=producer->second;
        if (meta.dxil || producer_lines<64) {
            ++producer_lines;
            meta.emitted=true;
            log("producer-signature spv=%" PRIx64 " dxil=%s physical_store=%u atomic64=%u cas32=%u cmd=%" PRIx64 " op=%s",
                t.hash,meta.dxil?meta.dxil:"unknown",meta.physical_write,meta.atomic64,meta.cas32,key(cb),op);
        }
    }""")
work=work.replace("    auto inspect=", "    bool skip=false;\n    auto inspect=")
work=work.replace("            add_region(r);", """            add_region(r);
            if (compute && r.memory && !strcmp(op,"dispatch-base")) {
                snapshot_before_dispatch(cb,c,r);
                skip=skip_visibility();
                if (skip && reader_logs<160)
                    log("ablation skipped-viscopy cmd=%" PRIx64 " shader=%s",key(cb),t.dxil);
            }""")
work=work.replace("    } else inspect({int(t.word),t.bias});\n}", "    } else if (t.word<32) inspect({int(t.word),t.bias});\n    return skip;\n}")
src=src[:a]+work+src[b:]
src=src.replace('NEXT(CmdDispatchBase,c); work(c,true,"dispatch-base"); next(c,bx,by,bz,x,y,z);',
                'NEXT(CmdDispatchBase,c); if (!work(c,true,"dispatch-base")) next(c,bx,by,bz,x,y,z);')
src=src.replace('native_descriptor_heap=%u",','native_descriptor_heap=%u mode=%s",')
src=src.replace('device->vk.enabled_extensions.EXT_descriptor_heap);',
                'device->vk.enabled_extensions.EXT_descriptor_heap,skip_visibility()?"skip-viscopy":"readback");')
at=src.index("static const Target *stage(")
src=src[:at]+(here/"identifiers.inc").read_text()+"\n"+src[at:]
a=src.index("    for (auto p=",src.index("static const Target *stage("))
b=src.index("    return nullptr;",a)
src=src[:a]+"""    for (auto p=(const VkBaseInStructure *)s.pNext; p; p=p->pNext) {
        if (p->sType==VK_STRUCTURE_TYPE_SHADER_MODULE_CREATE_INFO)
            if (auto t=target(reinterpret_cast<const VkShaderModuleCreateInfo *>(p))) return t;
        if (p->sType==VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_MODULE_IDENTIFIER_CREATE_INFO_EXT)
            return lookup_stage_identifier(
                reinterpret_cast<const VkPipelineShaderStageModuleIdentifierCreateInfoEXT *>(p),s.stage);
    }
"""+src[b:]
src=src.replace("    HOOK(DestroyShaderModule, DestroyShaderModule);", """    HOOK(DestroyShaderModule, DestroyShaderModule);
    HOOK(GetShaderModuleIdentifierEXT, GetShaderModuleIdentifierEXT);
    HOOK(GetShaderModuleCreateInfoIdentifierEXT, GetShaderModuleCreateInfoIdentifierEXT);""")
path.write_text(src)

for name, replacements in {
    "tu_device.h": [("struct tu_device_memory\n{",
       """void tu_re9_readback_submit(struct tu_queue *,const struct vk_queue_submit *,bool);
struct tu_device_memory
{""")],
    "tu_queue.cc": [
        ("   struct tu_cmd_buffer **cmd_buffers =\n",
         "   tu_re9_readback_submit(queue,vk_submit,false);\n\n   struct tu_cmd_buffer **cmd_buffers =\n"),
        ("   tu_debug_bos_print_stats(device);",
         "   tu_re9_readback_submit(queue,vk_submit,true);\n\n   tu_debug_bos_print_stats(device);")],
}.items():
    path=root/name
    src=path.read_text()
    for old,new in replacements:
        if new not in src:
            assert src.count(old)==1,(name,old,src.count(old))
            src=src.replace(old,new)
    path.write_text(src)

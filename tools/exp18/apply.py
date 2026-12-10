#!/usr/bin/env python3
from pathlib import Path
import runpy
import sys

here=Path(__file__).resolve().parent
mesa=Path(sys.argv[1]).resolve()
runpy.run_path(str(here.parent/"exp17/apply.py"))
root=mesa/"src/freedreno/vulkan"

def edit(src, old, new):
    if new in src:
        return src
    assert src.count(old)==1,old
    return src.replace(old,new)

path=root/"tu_re9_visibility.cc"
src=path.read_text().replace("RE9EXP17","RE9EXP18").replace("EXP17 ACTIVE","EXP18 ACTIVE")
src=src.replace('#include "tu_qsa_suspect_repair.h"', '#include "tu_qsa_suspect_modes.h"\n#include "vk_shader_module.h"')
(root/"tu_qsa_suspect_modes.h").write_bytes((here/"qsa_suspect_modes.h").read_bytes())
at=src.index("static bool repair_visibility_module(")
# Audit helpers must precede the repair helper and use the identifier table.
start=src.index("struct CachedShader {",at)
end=src.index("static void remember_identifier",start)
ident=src[start:end]
src=src[:start]+src[end:]
src=src[:at]+ident+(here/"audit.inc").read_text()+"\n"+src[at:]
src=edit(src,"    const bool suspect=repair_qsa_suspect(in->pCode,in->codeSize,words);",
    "    const unsigned mode=tu_re9_repair_mode();\n    const bool suspect=repair_qsa_suspect(in->pCode,in->codeSize,words,mode);")
src=edit(src,"    out.codeSize=words.size()*sizeof(uint32_t);",
"""    out.codeSize=words.size()*sizeof(uint32_t);
    {
        LOCK;
        auto effective=hash(out.pCode,out.codeSize);
        audited_bytes.emplace(effective,AuditModule{hash(in->pCode,in->codeSize),effective,
                              suspect && !(mode&RE9_ATOMIC)});
    }""")
src=edit(src,"nonuniform=%u dead_atomic_load=removed\",", "nonuniform=%u dead_atomic_load=%s\",")
src=edit(src,"suspect?22u:14u);", 'suspect ? ((mode&RE9_NONUNIFORM)?22u:0u) : 14u,\n                            suspect && !(mode&RE9_ATOMIC)?"retained":"removed");')
src=edit(src,"    if (it!=shaders.end()) remember_identifier(out,it->second);",
"""    if (it!=shaders.end()) {
        remember_identifier(out,it->second);
        auto audit=audited_module_bytes(m);
        if (audit.source && out->identifierSize<=VK_MAX_SHADER_MODULE_IDENTIFIER_SIZE_EXT)
            save(audited_ids,hash(out->identifier,out->identifierSize),audit);
    }""")
src=edit(src,"    remember_identifier(out,target(info));",
"""    remember_identifier(out,target(info));
    auto audit=words.empty()?audit_bytes(info->pCode,info->codeSize):audit_bytes(fixed.pCode,fixed.codeSize);
    if (audit.source && out->identifierSize<=VK_MAX_SHADER_MODULE_IDENTIFIER_SIZE_EXT)
        save(audited_ids,hash(out->identifier,out->identifierSize),audit);""")
src=edit(src,'physical_store=%u atomic64=%u cas32=', 'physical_store=%u original_atomic64=%u cas32=')
src=edit(src,'native_descriptor_heap=%u mode=%s",','native_descriptor_heap=%u mode=%s shader_mode=%u",')
src=edit(src,'skip_visibility()?"skip-viscopy":"readback");','skip_visibility()?"skip-viscopy":"readback",tu_re9_repair_mode());')
src=edit(src,'{ NEXT(CmdDispatchIndirect,c); work(c,true,"dispatch-indirect"); next(c,b,o); }',
"""{
    NEXT(CmdDispatchIndirect,c);
    {
        LOCK;
        static unsigned reports=0;
        auto command=commands.find(key(c));
        if (command!=commands.end() && reports<16) {
            auto pipeline=pipelines.find(command->second.compute);
            if (pipeline!=pipelines.end() && pipeline->second->hash==suspect_shader) {
                ++reports;
                auto buffer=buffers.find(key(b));
                if (buffer!=buffers.end()) {
                    const auto &info=buffer->second;
                    bool in_range=o<=info.size && info.size-o>=12 && !(o&3);
                    log("suspect-indirect cmd=%" PRIx64 " buffer=%" PRIx64 " va=%" PRIx64
                        " offset=%" PRIu64 " size=%" PRIu64 " in_range=%u",
                        key(c),key(b),info.address,o,info.size,in_range);
                }
            }
        }
    }
    work(c,true,"dispatch-indirect");
    next(c,b,o);
}""")
path.write_text(src)

path=root/"tu_device.h"
src=path.read_text()
readback_decl="void tu_re9_readback_submit(struct tu_queue *,const struct vk_queue_submit *,bool);\n"
src=src.replace(readback_decl,"")
src=edit(src,"struct tu_device_memory\n{",
"""unsigned tu_re9_repair_mode();
unsigned tu_re9_audit_input(const VkPipelineShaderStageCreateInfo *,bool,uint64_t *);
"""+readback_decl+"struct tu_device_memory\n{")
path.write_text(src)

path=root/"tu_device.cc"
src=path.read_text()
src=edit(src,"   _mesa_blake3_update(&ctx, &device->uche_trap_base, sizeof(device->uche_trap_base));",
"""   const unsigned re9_mode=tu_re9_repair_mode();
   _mesa_blake3_update(&ctx,&re9_mode,sizeof(re9_mode));
   _mesa_blake3_update(&ctx, &device->uche_trap_base, sizeof(device->uche_trap_base));""")
path.write_text(src)

path=root/"tu_pipeline.cc"
src=path.read_text()
src=edit(src,"#include \"tu_cmd_buffer.h\"","#include <android/log.h>\n#include \"tu_cmd_buffer.h\"")
src=edit(src,"   char *nir_initial_disasm = NULL;", """   uint64_t re9_original=0;
   const bool re9_compiled=shader==nullptr;
   const auto re9_audit=tu_re9_audit_input(stage_info,shader!=nullptr,&re9_original);
   char *nir_initial_disasm = NULL;""")
src=edit(src,"      struct tu_shader_info info = {};\n      tu_lower_nir(dev, nir, &key, &ir3_key, &info);",
"""      if (re9_audit && nir) {
         unsigned atomics64=0, loads64=0;
         nir_foreach_function_impl(impl,nir) {
            nir_foreach_block(block,impl) {
               nir_foreach_instr(instr,block) {
                  if (instr->type!=nir_instr_type_intrinsic) continue;
                  auto intr=nir_instr_as_intrinsic(instr);
                  switch (intr->intrinsic) {
                  case nir_intrinsic_load_ssbo: loads64+=intr->def.bit_size==64; break;
                  case nir_intrinsic_ssbo_atomic:
                  case nir_intrinsic_ssbo_atomic_swap:
                  case nir_intrinsic_global_atomic:
                  case nir_intrinsic_global_atomic_swap:
                     atomics64+=intr->def.bit_size==64;
                     break;
                  default: break;
                  }
               }
            }
         }
         __android_log_print(ANDROID_LOG_INFO,"RE9EXP18",
            "nir original=%016llx ssbo_load64=%u atomic_rmw64=%u",
            (unsigned long long)re9_original,loads64,atomics64);
      }
      struct tu_shader_info info = {};
      tu_lower_nir(dev, nir, &key, &ir3_key, &info);""")
src=edit(src,"   pipeline->instrlen = v->instrlen;",
"""   if (re9_audit)
      __android_log_print(ANDROID_LOG_INFO,"RE9EXP18",
         "ir3-selected original=%016llx instrlen=%u compiled=%u",
         (unsigned long long)re9_original,v->instrlen,re9_compiled);
   pipeline->instrlen = v->instrlen;""")
# The pre-cache flag is the authoritative distinction for this pipeline.
path.write_text(src)

path=root/"tu_knl_kgsl.cc"
src=path.read_text()
src=edit(src,"static VkResult\nkgsl_timestamp_error(", (here/"fault.inc").read_text()+"static VkResult\nkgsl_timestamp_error(")
src=edit(src,"""   if (error==EDEADLK || error==EPROTO || error==ENOENT)
      __android_log_print(ANDROID_LOG_ERROR,"RE9KGSL",
                          "timestamp-failure ctx=%u target=%u op=%s errno=%d",
                          context_id,timestamp,operation,error);""",
"""   if (error==EDEADLK || error==EPROTO || error==ENOENT) {
      __android_log_print(ANDROID_LOG_ERROR,"RE9KGSL",
                          "timestamp-failure ctx=%u target=%u op=%s errno=%d",
                          context_id,timestamp,operation,error);
      if (error!=ENOENT) re9_log_fault_report(device,context_id);
   }""")
path.write_text(src)
src=edit(src,"#include <android/log.h>","#include <android/log.h>\n#include <sys/system_properties.h>")
src=edit(src,"""   int ret = safe_ioctl(dev->physical_device->local_fd, IOCTL_KGSL_DRAWCTXT_CREATE, &req);
   if (ret)
      return ret;""",
"""   bool fault_info=false;
   if (static_cast<uint32_t>(dev->physical_device->dev_id.chip_id)==0x07030002u) {
      char property[PROP_VALUE_MAX]{};
      fault_info=__system_property_get("debug.re9vis.fault",property)>0 && !strcmp(property,"1");
      if (fault_info) req.flags|=KGSL_CONTEXT_FAULT_INFO;
   }
   int ret = safe_ioctl(dev->physical_device->local_fd, IOCTL_KGSL_DRAWCTXT_CREATE, &req);
   if (ret && fault_info && (errno==EINVAL || errno==EOPNOTSUPP)) {
      fault_info=false;
      req.flags&=~KGSL_CONTEXT_FAULT_INFO;
      ret=safe_ioctl(dev->physical_device->local_fd, IOCTL_KGSL_DRAWCTXT_CREATE, &req);
   }
   if (ret)
      return ret;
   if (fault_info)
      __android_log_print(ANDROID_LOG_INFO,"RE9KGSL","fault-info ctx=%u enabled=1",req.drawctxt_id);""")
path.write_text(src)

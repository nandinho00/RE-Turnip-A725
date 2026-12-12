#!/usr/bin/env python3
from pathlib import Path
import runpy
import sys

here=Path(__file__).resolve().parent
mesa=Path(sys.argv[1]).resolve()
runpy.run_path(str(here.parent/"exp18/apply.py"))
root=mesa/"src/freedreno/vulkan"

def edit(src, old, new):
    if new in src:
        return src
    assert src.count(old)==1,old
    return src.replace(old,new)

path=root/"tu_re9_visibility.cc"
s=path.read_text().replace("RE9EXP18","RE9EXP19").replace("EXP18 ACTIVE","EXP19 ACTIVE")
s=edit(s,"    unsigned snapshot{};", "    unsigned snapshot{}, indirect_snapshot{};")
s=edit(s,"    bool submitted{}, finished{}, reused{};",
         "    bool submitted{}, finished{}, reused{}, indirect{};")
s=edit(s,"static std::array<Snapshot,8> snapshots;", "static std::array<Snapshot,16> snapshots;")
s=edit(s,"static void snapshot_before_dispatch(VkCommandBuffer cb,Command &state,const Region &r)",
         "static void snapshot_before_dispatch(VkCommandBuffer cb,Command &state,const Region &r,bool indirect=false)")
s=edit(s,"    if (state.snapshot || !r.address || r.size<window_count*window_bytes ||\n        ((r.address|r.size)&7) || cmd->state.pass ||",
"""    auto &snapshot_id=indirect ? state.indirect_snapshot : state.snapshot;
    const uint32_t align=indirect ? 3 : 7;
    if (snapshot_id || !r.address || r.size<(indirect ? 12 : window_count*window_bytes) ||
        ((r.address|r.size)&align) || cmd->state.pass ||""")
s=edit(s,"    auto slot=std::find_if(snapshots.begin(),snapshots.end(),[](const Snapshot &s){return !s.device;});\n    if (slot==snapshots.end()) return;",
"""    auto first=snapshots.begin()+(indirect ? 8 : 0);
    auto last=first+8;
    auto slot=std::find_if(first,last,[](const Snapshot &s){return !s.device;});
    if (slot==last) return;""")
s=edit(s,"    state.snapshot=unsigned(slot-snapshots.begin())+1;", "    slot->indirect=indirect;\n    snapshot_id=unsigned(slot-snapshots.begin())+1;")
s=edit(s,"    for (unsigned i=0;i<window_count;i++) {\n        const uint64_t offset=((r.size-window_bytes)/8*i/(window_count-1))*8;",
"""    for (unsigned i=0;i<(indirect ? 1 : window_count);i++) {
        const uint64_t offset=indirect ? 0 : ((r.size-window_bytes)/8*i/(window_count-1))*8;""")
s=edit(s,"        tu_cs_emit(&cmd->cs,window_bytes/4);","        tu_cs_emit(&cmd->cs,indirect ? 3 : window_bytes/4);")
s=edit(s,"state.snapshot,slot->order,key(cb),r.address);","snapshot_id,slot->order,key(cb),r.address);")
s=edit(s,"    unsigned zero=0, ones=0, other=0, unchanged=0;",
"""    if (s.indirect) {
        uint32_t args[3], initial[3];
        memcpy(args,s.staging->map,sizeof(args));
        uint64_t canaries[2]={canary(s.order,0),canary(s.order,1)};
        memcpy(initial,canaries,sizeof(initial));
        const bool changed=args[0]!=initial[0] && args[1]!=initial[1] && args[2]!=initial[2];
        log("indirect-args ctx=%u order=%" PRIu64 " fence=%u control=%s x=%u y=%u z=%u within_limits=%u",
            queue->msm_queue_id,s.order,s.fence,changed?"pass":"unchanged",
            args[0],args[1],args[2],changed && args[0]<=65535 && args[1]<=65535 && args[2]<=65535);
        return;
    }
    unsigned zero=0, ones=0, other=0, unchanged=0;""")
a=s.index("        if (!command.snapshot) continue;")
b=s.index("\n    }\n    for (auto &s:snapshots)",a)
s=s[:a]+"""        for (const unsigned id : {command.snapshot,command.indirect_snapshot}) {
            if (!id) continue;
            auto &s=snapshots[id-1];
            if (s.device!=queue->device || s.finished) continue;
            if (s.submitted) { s.reused=true; continue; }
            s.submitted=true;
            s.queue=queue;
            s.fence=queue->fence;
            log("readback-submitted id=%u order=%" PRIu64 " queue=%u fence=%u",
                id,s.order,queue->msm_queue_id,s.fence);
        }"""+s[b:]
s=edit(s,"static void release_snapshots(tu_device *device)\n{",
"""void tu_re9_poll_indirect(tu_queue *queue)
{
    std::unique_lock<std::mutex> lock(mutex,std::try_to_lock);
    if (lock.owns_lock())
        for (auto &s:snapshots)
            if (s.indirect) poll_snapshot(queue,s);
}

static void release_snapshots(tu_device *device)
{""")
s=edit(s,"VKFN(void, CmdDispatchIndirect,", (here/"args.inc").read_text()+"\nVKFN(void, CmdDispatchIndirect,")
s=edit(s,'    work(c,true,"dispatch-indirect");\n    next(c,b,o);',
         '    work(c,true,"dispatch-indirect");\n    if (!suspect_indirect_args(c,b,o)) next(c,b,o);')
s=edit(s,'mode=%s shader_mode=%u",','mode=%s shader_mode=%u indirect_mode=%u",')
s=edit(s,'skip_visibility()?"skip-viscopy":"readback",tu_re9_repair_mode());',
         'skip_visibility()?"skip-viscopy":"readback",tu_re9_repair_mode(),indirect_mode());')
path.write_text(s)

path=root/"tu_device.h"
s=path.read_text()
s=s.replace("void tu_re9_poll_indirect(struct tu_queue *);\n","")
mode_decl="unsigned tu_re9_repair_mode();\n"
audit_decl="unsigned tu_re9_audit_input(const VkPipelineShaderStageCreateInfo *,bool,uint64_t *);\n"
s=s.replace(mode_decl,"").replace(audit_decl,"")
s=edit(s,"struct tu_device_memory\n{","void tu_re9_poll_indirect(struct tu_queue *);\n"+mode_decl+audit_decl+"struct tu_device_memory\n{")
path.write_text(s)

path=root/"tu_knl_kgsl.cc"
s=path.read_text()
s=edit(s,"         int read_errno=timestamp(KGSL_TIMESTAMP_RETIRED,next_retired);",
         "         int read_errno=timestamp(KGSL_TIMESTAMP_RETIRED,next_retired);\n         if (!read_errno) tu_re9_poll_indirect(queue);")
path.write_text(s)

path=root/"tu_pipeline.cc"
s=path.read_text()
s=edit(s,'#include <android/log.h>','#include <android/log.h>\n#include <atomic>')
s=s.replace('"RE9EXP18"','"RE9EXP19"')
s=edit(s,"   pipeline->instrlen = v->instrlen;", (here/"ir3.inc").read_text()+"   pipeline->instrlen = v->instrlen;")
# OpAtomicLoad lowers to load_deref, so include any load still marked ACCESS_ATOMIC.
s=edit(s,"         unsigned atomics64=0, loads64=0;",
         "         unsigned atomics64=0, loads64=0, deref_atomic_load64=0;")
s=edit(s,"                  case nir_intrinsic_load_ssbo: loads64+=intr->def.bit_size==64; break;",
"""                  case nir_intrinsic_load_deref:
                     deref_atomic_load64+=intr->def.bit_size==64 && (nir_intrinsic_access(intr)&ACCESS_ATOMIC);
                     break;
                  case nir_intrinsic_load_ssbo: loads64+=intr->def.bit_size==64; break;""")
s=edit(s,'ssbo_load64=%u atomic_rmw64=%u",','ssbo_load64=%u atomic_rmw64=%u atomic_deref64=%u",')
s=edit(s,'(unsigned long long)re9_original,loads64,atomics64);',
         '(unsigned long long)re9_original,loads64,atomics64,deref_atomic_load64);')
path.write_text(s)

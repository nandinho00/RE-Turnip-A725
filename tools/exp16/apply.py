#!/usr/bin/env python3
"""Capture the unknown producer and correlate its recorded batches to KGSL."""
from pathlib import Path
import runpy
import sys

here = Path(__file__).resolve().parent
mesa = Path(sys.argv[1]).resolve()
runpy.run_path(str(here.parent / "exp15/apply.py"))
path = mesa / "src/freedreno/vulkan/tu_re9_visibility.cc"
src = path.read_text().replace("EXP15 ACTIVE", "EXP16 ACTIVE").replace("RE9EXP15", "RE9EXP16")

def edit(old, new):
    global src
    assert src.count(old) == 1, old
    src = src.replace(old, new)

edit("static void dump_visibility_producer(", """static constexpr uint64_t suspect_shader=UINT64_C(0x9491a5106b7f9d48);
static void dump_visibility_producer(""")
edit("    if (h!=observed && (!dxil || strcmp(dxil,\"07e43d096e42a457\"))) return;",
     """    if (h!=suspect_shader && h!=observed && (!dxil || strcmp(dxil,"07e43d096e42a457"))) return;""")
edit("""    auto entry=std::find(dumped.begin(),dumped.end(),uint64_t(0));
    if (entry==dumped.end() || std::find(dumped.begin(),dumped.end(),h)!=dumped.end()) return;
    *entry=h;""", """    const unsigned slot=h==suspect_shader ? 1 : 0;
    if (dumped[slot]) return;
    dumped[slot]=h;""")
# Keep the hash in the pipeline map even if the opcode heuristic finds no stores.
edit("    if (!indices.count && !meta.dxil && !meta.physical_write && !meta.atomic64) return nullptr;",
     "    if (h!=suspect_shader && !indices.count && !meta.dxil && !meta.physical_write && !meta.atomic64) return nullptr;")
edit("    unsigned snapshot{};", "    unsigned snapshot{};\n    uint64_t suspect_first{}, suspect_last{};\n    uint32_t suspect_calls{};")
edit("    const auto &t=*p->second;", """    const auto &t=*p->second;
    if (t.hash==suspect_shader) {
        c.suspect_last=++trace_order;
        if (!c.suspect_first) c.suspect_first=c.suspect_last;
        ++c.suspect_calls;
    }""")
# Record after the actual native submit, independently of the budget for
# shader trace and Vulkan submission logs. The kernel supplies queue->fence.
edit("""        if (state==commands.end() || !state->second.snapshot) continue;
        auto &s=snapshots[state->second.snapshot-1];""", """        if (state==commands.end()) continue;
        const auto &command=state->second;
        static unsigned correlated;
        if (command.suspect_calls && correlated<48) {
            ++correlated;
            __android_log_print(ANDROID_LOG_INFO,"RE9KGSL",
                "suspect-submit spv=%016" PRIx64 " ctx=%u timestamp=%u cmd=%" PRIx64
                " calls=%u first_order=%" PRIu64 " last_order=%" PRIu64,
                suspect_shader,queue->msm_queue_id,unsigned(queue->fence),
                key(vk_command_buffer_to_handle(submit->command_buffers[i])),
                command.suspect_calls,command.suspect_first,command.suspect_last);
        }
        if (!command.snapshot) continue;
        auto &s=snapshots[command.snapshot-1];""")
path.write_text(src)

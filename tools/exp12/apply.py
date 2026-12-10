#!/usr/bin/env python3
"""Apply EXP12 on top of the EXP11 diagnostic integration."""
import runpy
import sys
from pathlib import Path

here = Path(__file__).resolve().parent
mesa = Path(sys.argv[1]).resolve()
runpy.run_path(str(here.parent / "exp11/apply.py"))
path = mesa / "src/freedreno/vulkan/tu_re9_visibility.cc"
src = path.read_text().replace("RE9EXP11", "RE9EXP12").replace("EXP11 ACTIVE", "EXP12 ACTIVE")
src = '#include "compiler/spirv/spirv.h"\n#include <vector>\n' + src
at = src.index("static const Target *target(")
src = src[:at] + (here / "spirv.inc").read_text() + "\n" + src[at:]
src = src.replace("    for (const auto &t : targets) if (h == t.hash) return &t;\n    return nullptr;", """    for (const auto &t : targets) if (h == t.hash) return &t;
    auto previous=writer_modules.find(h);
    if (previous!=writer_modules.end()) return &previous->second.target;
    if (writer_modules.size()>=4096) return nullptr;
    auto indices=inspect_writers(info);
    if (!indices.count) return nullptr;
    auto entry=writer_modules.emplace(h,WriterModule{{h,"writer",0,0},indices});
    return &entry.first->second.target;""")
src = src.replace('if (r==VK_SUCCESS) if (auto t=target(i)) { LOCK; save(shaders,key(*o),t); log("module dxil=%s spv=%" PRIx64,t->dxil,t->hash); }',
                  '''if (r==VK_SUCCESS) {
        LOCK;
        if (auto t=target(i)) {
            save(shaders,key(*o),t);
            if (!writer_modules.count(t->hash))
                log("module dxil=%s spv=%" PRIx64,t->dxil,t->hash);
        }
    }''')
src = src.replace("graphics_words[3]{}, compute_words[3]{}", "graphics_words[32]{}, compute_words[32]{}")
src = src.replace("word<3 &&", "word<32 &&")
src = src.replace("    bool matched{};", """    bool matched{};
    uint64_t global_src_stages{},global_dst_stages{},global_src_access{},global_dst_access{};
    uint32_t global_count{};
    uint64_t first_global{},last_global{};""")
src = src.replace("static std::array<Event, 2048> history{};", "")
src = src.replace("static std::array<uint64_t, 32> watched{};\n", "")
src = src.replace("static unsigned history_serial;", "static unsigned history_serial;\nstatic uint64_t trace_order;")
start=src.index("static void event(")
end=src.index("static uint64_t buffer_at",start)
src=src[:start]+"""static void record_region_event(Event e);
static void event(const char *op,uint64_t cmd,uint64_t a,uint64_t b,uint64_t x,uint64_t y,uint64_t size,
                  uint64_t src_stages=0,uint64_t dst_stages=0,uint64_t src_access=0,uint64_t dst_access=0)
{
    Event e{++history_serial,op,cmd,a,b,x,y,size,src_stages,dst_stages,src_access,dst_access};
    record_region_event(e);
}
"""+src[end:]
src=src.replace("uint64_t cmd, a, b, x, y, size; };", "uint64_t cmd, a, b, x, y, size,src_stages,dst_stages,src_access,dst_access; };")
start=src.index("static void show_view")
end=src.index("static bool sample",start)
src=src[:start]+src[end:]
start=src.index("static void work(")
end=src.index("#define VKFN",start)
ext=(here/"regions.inc").read_text().replace("static void report_event(const Event &e,const Region *new_region=nullptr)",
                                            "static void report_event(const Event &e,const Region *new_region)")
ext=ext.replace("    emit(e);",'''    emit(e);
    if (e.src_access || e.dst_access)
        log("buffer-sync record=%u stages=%" PRIx64 "/%" PRIx64 " access=%" PRIx64 "/%" PRIx64,
            e.serial,e.src_stages,e.dst_stages,e.src_access,e.dst_access);''')
src=src[:start]+ext+"\n"+src[end:]
src=src.replace(" for(auto &w:watched) if(w==key(b))w=0;", "")
src=src.replace("      for (auto &handle : watched) if (handle == key(b)) handle = 0;", "")
src=src.replace("memory_sizes.erase(key(m)); maps.erase(key(m));", """memory_sizes.erase(key(m)); maps.erase(key(m)); allocation_ids.erase(key(m));
      for (unsigned i=0;i<region_count;) {
          if (regions[i].memory==key(m)) regions[i]=regions[--region_count];
          else ++i;
      }""")
src=src.replace('    event("bind-memory",0,key(buffer),0,key(mem),off,0);','')
src=src.replace('save(memory_sizes,key(*m),i->allocationSize);',
                'save(memory_sizes,key(*m),i->allocationSize); save(allocation_ids,key(*m),++allocation_serial);')
a=src.index("    LOCK;",src.index("static void barriers("))
b=src.index("\n}",a)
src=src[:a]+"""    LOCK;
    for (uint32_t j=0;j<i->bufferMemoryBarrierCount;j++) {
        const auto &b=i->pBufferMemoryBarriers[j];
        event("buffer-barrier",key(c),key(b.buffer),0,b.offset,0,b.size,
              b.srcStageMask,b.dstStageMask,b.srcAccessMask,b.dstAccessMask);
    }
    auto cmd=commands.find(key(c));
    if (cmd==commands.end()) return;
    for (uint32_t j=0;j<i->memoryBarrierCount;j++) {
        const auto &b=i->pMemoryBarriers[j];
        constexpr VkAccessFlags2 writes=VK_ACCESS_2_SHADER_WRITE_BIT |
            VK_ACCESS_2_SHADER_STORAGE_WRITE_BIT | VK_ACCESS_2_TRANSFER_WRITE_BIT |
            VK_ACCESS_2_MEMORY_WRITE_BIT | VK_ACCESS_2_HOST_WRITE_BIT;
        constexpr VkAccessFlags2 uses=VK_ACCESS_2_SHADER_READ_BIT |
            VK_ACCESS_2_SHADER_STORAGE_READ_BIT | VK_ACCESS_2_SHADER_WRITE_BIT |
            VK_ACCESS_2_SHADER_STORAGE_WRITE_BIT | VK_ACCESS_2_MEMORY_READ_BIT |
            VK_ACCESS_2_MEMORY_WRITE_BIT;
        if (!(b.srcAccessMask&writes) || !(b.dstAccessMask&uses)) continue;
        auto &s=cmd->second;
        ++s.global_count;
        s.last_global=++trace_order;
        if (!s.first_global) s.first_global=s.last_global;
        s.global_src_stages|=b.srcStageMask;
        s.global_dst_stages|=b.dstStageMask;
        s.global_src_access|=b.srcAccessMask;
        s.global_dst_access|=b.dstAccessMask;
    }"""+src[b:]
# Keep sync output on a separate budget and summarize relevant global masks.
src=src.replace('    NEXT(QueueSubmit2,queue);','    NEXT(QueueSubmit2,queue);')
src=src.replace("if (state==commands.end() || !state->second.matched) continue;", """if (state==commands.end() || !state->second.matched || sync_logs>=160) continue;
                ++sync_logs;
                const auto &s=state->second;
                if (s.global_count)
                    log("sync-summary cmd=%" PRIx64 " count=%u first_order=%" PRIu64 " last_order=%" PRIu64 " stages=%" PRIx64 "/%" PRIx64
                        " access=%" PRIx64 "/%" PRIx64,key(cb),s.global_count,s.first_global,s.last_global,s.global_src_stages,
                        s.global_dst_stages,s.global_src_access,s.global_dst_access);""")
src=src.replace('for (uint32_t j=0; j<n; ++j)\n                    log(', 'for (uint32_t j=0; j<n && sync_logs<160; ++j,++sync_logs)\n                    log(')
# Retain the fragment producer when a graphics pipeline also has another shader
# with storage-buffer writes.
src=src.replace("for (uint32_t k=0;k<i[j].stageCount && !t;k++) t=stage(i[j].pStages[k]);", """for (uint32_t k=0;k<i[j].stageCount;k++) {
                const auto &shader=i[j].pStages[k];
                if (auto candidate=stage(shader))
                    if (!t || shader.stage==VK_SHADER_STAGE_FRAGMENT_BIT) t=candidate;
            }""")
src=src.replace("if (info->stageFlags & VK_SHADER_STAGE_FRAGMENT_BIT)", "if (info->stageFlags & VK_SHADER_STAGE_ALL_GRAPHICS)")
path.write_text(src)

#!/usr/bin/env python3
import runpy
import sys
from pathlib import Path

here=Path(__file__).resolve().parent
mesa=Path(sys.argv[1]).resolve()
runpy.run_path(str(here.parent/"exp13/apply.py"))
root=mesa/"src/freedreno/vulkan"

def edit(source, old, new):
    if new in source:
        return source
    assert source.count(old)==1,old
    return source.replace(old,new)

path=root/"tu_queue.h"
src=path.read_text()
src=edit(src,"struct tu_queue\n{","struct re9_kgsl_monitor;\n\nstruct tu_queue\n{")
src=edit(src,"   unsigned render_pass_idx;","   unsigned render_pass_idx;\n   struct re9_kgsl_monitor *re9_monitor;")
path.write_text(src)

path=root/"tu_knl_kgsl.cc"
src=path.read_text()
src=edit(src,"#include <errno.h>","#include <atomic>\n#include <new>\n#include <android/log.h>\n#include <unistd.h>\n#include <errno.h>")
if "// Runs independently of Vulkan calls" in src:
    a=src.index("// Runs independently of Vulkan calls")
    b=src.index("static int\nkgsl_submitqueue_new(",a)
    src=src[:a]+src[b:]
src=edit(src,"static int\nkgsl_submitqueue_new(",(here/"monitor.inc").read_text()+"\nstatic int\nkgsl_submitqueue_new(")
src=edit(src,"   queue->msm_queue_id = req.drawctxt_id;","""   queue->msm_queue_id = req.drawctxt_id;
   queue->re9_monitor = nullptr;
   if (static_cast<uint32_t>(dev->physical_device->dev_id.chip_id)==0x07030002u) {
      auto monitor=new (std::nothrow) re9_kgsl_monitor{};
      if (monitor) {
         monitor->queue=queue;
         if (!pthread_create(&monitor->thread,nullptr,re9_kgsl_monitor_main,monitor))
            queue->re9_monitor=monitor;
         else
            delete monitor;
      }
      __android_log_print(ANDROID_LOG_INFO,"RE9KGSL","monitor ctx=%u active=%u",
                          queue->msm_queue_id,queue->re9_monitor!=nullptr);
   }""")
src=edit(src,"   struct kgsl_drawctxt_destroy req = {","""   if (auto monitor=queue->re9_monitor) {
      monitor->stop.store(true,std::memory_order_relaxed);
      pthread_join(monitor->thread,nullptr);
      delete monitor;
      queue->re9_monitor=nullptr;
   }
   struct kgsl_drawctxt_destroy req = {""")
src=edit(src,"\nkgsl_queue_submit(struct tu_queue *queue,","\nkgsl_queue_submit_impl(struct tu_queue *queue,")
src=edit(src,"static const struct tu_knl kgsl_knl_funcs = {","""static VkResult
kgsl_queue_submit(struct tu_queue *queue, void *submit, struct vk_sync_wait *waits,
                  uint32_t wait_count, struct vk_sync_signal *signals,uint32_t signal_count,
                  struct tu_u_trace_submission_data *trace)
{
   auto m=queue->re9_monitor;
   if (m) {
      m->entered.fetch_add(1);
      m->active.store(true,std::memory_order_release);
   }
   const auto result=kgsl_queue_submit_impl(queue,submit,waits,wait_count,signals,signal_count,trace);
   if (m) {
      if (result!=VK_SUCCESS) {
         m->last_error.store(result);
         m->failures.fetch_add(1);
      }
      m->returned.fetch_add(1);
   }
   return result;
}

static const struct tu_knl kgsl_knl_funcs = {""")
src=edit(src,"   p_atomic_set(&queue->fence, timestamp);","""   p_atomic_set(&queue->fence, timestamp);
   if (auto m=queue->re9_monitor) {
      m->submitted.store(timestamp,std::memory_order_relaxed);
      m->accepted.fetch_add(1,std::memory_order_release);
   }""")
src=edit(src,"      profiling_submitted = profiling_buffer && (ret == 0 || error == EPROTO);","""      profiling_submitted = profiling_buffer && (ret == 0 || error == EPROTO);
      if (ret && queue->re9_monitor) queue->re9_monitor->submit_errno.store(error);""")
src=edit(src,"            result = vk_device_set_lost(&queue->device->vk, \"bind submit failed: %s\\n\", strerror(error));","""            if (queue->re9_monitor) queue->re9_monitor->submit_errno.store(error);
            result = vk_device_set_lost(&queue->device->vk, "bind submit failed: %s\\n", strerror(error));""")
src=edit(src,"\nwait_timestamp_safe(struct tu_device *device,", "\nwait_timestamp_impl(struct tu_device *device,")
src=edit(src,"static VkResult\nkgsl_queue_wait_fence(", """static VkResult
wait_timestamp_safe(struct tu_device *device,unsigned int context_id,unsigned int timestamp,
                    uint64_t abs_timeout_ns,re9_kgsl_monitor *monitor)
{
   const bool can_block=get_relative_ms(abs_timeout_ns)!=0;
   auto result=wait_timestamp_impl(device,context_id,timestamp,abs_timeout_ns);
   if (monitor) {
      if (result==VK_TIMEOUT && can_block) monitor->timeouts.fetch_add(1);
      else if (result!=VK_SUCCESS && result!=VK_TIMEOUT) monitor->wait_errors.fetch_add(1);
   }
   return result;
}

static VkResult
kgsl_queue_wait_fence(""")
old_wait="   return wait_timestamp_safe(queue->device, queue->msm_queue_id, fence, abs_timeout_ns);"
new_wait="""   return wait_timestamp_safe(queue->device,queue->msm_queue_id,fence,abs_timeout_ns,
                              queue->re9_monitor);"""
legacy="   auto result=wait_timestamp_safe(queue->device,queue->msm_queue_id,fence,abs_timeout_ns);"
if legacy in src:
    a=src.index(legacy)
    b=src.index("\n}",a)
    src=src[:a]+new_wait+src[b:]
else:
    src=edit(src,old_wait,new_wait)
src=edit(src,"wait_timestamp_safe(device, s->queue->msm_queue_id, s->timestamp, abs_timeout_ns);",
             "wait_timestamp_safe(device,s->queue->msm_queue_id,s->timestamp,abs_timeout_ns,s->queue->re9_monitor);")
src=edit(src,"wait_timestamp_safe(device, queue->msm_queue_id, lowest_timestamp, MIN2(abs_timeout_ns, INT64_MAX));",
             "wait_timestamp_safe(device,queue->msm_queue_id,lowest_timestamp,MIN2(abs_timeout_ns,INT64_MAX),queue->re9_monitor);")
src=edit(src,"         if (value != KGSL_CTX_STAT_NO_ERROR &&","""         if (value!=KGSL_CTX_STAT_NO_ERROR)
            if (auto m=device->queues[i][q].re9_monitor) m->reset.store(value);
         if (value != KGSL_CTX_STAT_NO_ERROR &&""")
# Preserve the actual ioctl errno and an independent timestamp before the
# Vulkan device-lost translation discards the origin.
src=edit(src,"   /* - EPROTO - Device faulted since the last check;",
"""   if (error==EDEADLK || error==EPROTO || error==ENOENT)
      __android_log_print(ANDROID_LOG_ERROR,"RE9KGSL",
                          "timestamp-failure ctx=%u target=%u op=%s errno=%d",
                          context_id,timestamp,operation,error);

   /* - EPROTO - Device faulted since the last check;""")
# Poll monitor never consumes the clear-on-read reset property.
path.write_text(src)

path=root/"tu_re9_visibility.cc"
src=path.read_text().replace("RE9EXP13","RE9EXP14").replace("EXP13 ACTIVE","EXP14 ACTIVE")
src=edit(src,"static const Target *target(",(here/"dump.inc").read_text()+"\nstatic const Target *target(")
src=edit(src,"    auto meta=producer_info(info);","    auto meta=producer_info(info);\n    dump_visibility_producer(info,h,meta.dxil,indices);")
src=edit(src,"static constexpr unsigned window_bytes=window_elements*sizeof(uint64_t);","""static constexpr unsigned window_bytes=window_elements*sizeof(uint64_t);
static constexpr unsigned control_source=3072, control_dest=3064;
static constexpr uint64_t control_word=UINT64_C(0x4ce57982818d3ac6);
static uint64_t canary(uint64_t order,unsigned index)
{
    return UINT64_C(0x9b203d736ac9f200) ^ (order<<8) ^ index;
}""")
src=edit(src,"    state.snapshot=unsigned(slot-snapshots.begin())+1;","""    state.snapshot=unsigned(slot-snapshots.begin())+1;
    auto mapped=static_cast<uint8_t *>(stage->map);
    for (unsigned i=0;i<window_count*window_elements;i++) {
        const uint64_t value=canary(slot->order,i);
        memcpy(mapped+8*i,&value,8);
    }
    const auto initial=canary(slot->order,255);
    memcpy(mapped+control_dest,&initial,8);
    memcpy(mapped+control_source,&control_word,8);
    if (stage->cached_non_coherent)
        tu_bo_sync_cache(dev,stage,0,4096,TU_MEM_SYNC_CACHE_TO_GPU);
    std::atomic_thread_fence(std::memory_order_seq_cst);""")
src=edit(src,'    log("readback-recorded id=%u order=%" PRIu64',"""    tu_cs_emit_pkt7(&cmd->cs,CP_MEMCPY,5);
    tu_cs_emit(&cmd->cs,2);
    tu_cs_emit_qw(&cmd->cs,stage->iova+control_source);
    tu_cs_emit_qw(&cmd->cs,stage->iova+control_dest);
    tu_cs_emit_wfi(&cmd->cs);
    tu_cs_emit_pkt7(&cmd->cs,CP_WAIT_MEM_WRITES,0);
    log("readback-recorded id=%u order=%" PRIu64""")
src=edit(src,"tu_bo_sync_cache(s.device,s.staging,0,window_count*window_bytes,TU_MEM_SYNC_CACHE_FROM_GPU);",
"""tu_bo_sync_cache(s.device,s.staging,0,4096,TU_MEM_SYNC_CACHE_FROM_GPU);
    uint64_t marker;
    memcpy(&marker,static_cast<const uint8_t *>(s.staging->map)+control_dest,8);
    if (marker!=control_word) {
        log("readback-invalid order=%" PRIu64 " fence=%u control=%" PRIx64,s.order,s.fence,marker);
        return;
    }""")
src=edit(src,"    unsigned zero=0, ones=0, other=0;","    unsigned zero=0, ones=0, other=0, unchanged=0;")
src=edit(src,"        if (value==0) ++zero;","        if (value==canary(s.order,j)) ++unchanged;\n        else if (value==0) ++zero;")
src=edit(src,"    log(\"readback order=%\" PRIu64","""    if (unchanged) {
        log("readback-invalid order=%" PRIu64 " fence=%u unchanged=%u",s.order,s.fence,unchanged);
        return;
    }
    log("readback order=%" PRIu64""")
src=edit(src,"fence=%u windows=%u zero=%u","fence=%u control=pass windows=%u zero=%u")
path.write_text(src)

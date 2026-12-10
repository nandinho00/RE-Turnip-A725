// Runs independently of Vulkan calls and the shader log quotas. The thread
// owns no Vulkan objects and is joined before KGSL destroys its context.
struct re9_kgsl_monitor {
   tu_queue *queue;
   pthread_t thread;
   std::atomic<bool> stop{false}, active{false};
   std::atomic<uint32_t> entered{0}, returned{0}, accepted{0}, submitted{0};
   std::atomic<uint32_t> failures{0}, timeouts{0}, wait_errors{0}, reset{0};
   std::atomic<int> last_error{0}, submit_errno{0};
};

static void *
re9_kgsl_monitor_main(void *arg)
{
   auto &mon=*static_cast<re9_kgsl_monitor *>(arg);
   const auto queue=mon.queue;
   uint64_t last_gpu_progress=0, last_return=0, last_log=0;
   uint32_t retired=0, consumed=0, prev_return=0, prev_entered=0;
   uint32_t prev_failures=0, prev_timeouts=0, prev_errors=0, prev_reset=0;
   const char *previous="";
   bool have_retired=false, have_consumed=false, was_pending=false;
   while (!mon.stop.load(std::memory_order_relaxed)) {
      if (mon.active.load(std::memory_order_acquire)) {
         auto timestamp=[&](kgsl_timestamp_type type,uint32_t &value) {
            kgsl_cmdstream_readtimestamp_ctxtid req{};
            req.context_id=queue->msm_queue_id;
            req.type=type;
            int ret=ioctl(queue->device->fd,IOCTL_KGSL_CMDSTREAM_READTIMESTAMP_CTXTID,&req);
            if (ret==0) value=req.timestamp;
            return ret==0 ? 0 : errno;
         };
         uint32_t next_retired=retired,next_consumed=consumed;
         int read_errno=timestamp(KGSL_TIMESTAMP_RETIRED,next_retired);
         int consumed_errno=timestamp(KGSL_TIMESTAMP_CONSUMED,next_consumed);
         uint64_t now=os_time_get_nano();
         uint32_t entered=mon.entered.load(), returned=mon.returned.load();
         uint32_t last=mon.submitted.load(), accepted=mon.accepted.load(std::memory_order_acquire);
         uint32_t failures=mon.failures.load(),timeouts=mon.timeouts.load();
         uint32_t errors=mon.wait_errors.load(),reset=mon.reset.load();
         if (!last_gpu_progress || (!read_errno && (!have_retired || retired!=next_retired)) ||
             (!consumed_errno && (!have_consumed || consumed!=next_consumed)))
            last_gpu_progress=now;
         if (!last_return || returned!=prev_return || entered!=prev_entered)
            last_return=now;
         retired=next_retired;
         consumed=next_consumed;
         have_retired|=!read_errno;
         have_consumed|=!consumed_errno;
         bool pending=accepted && !read_errno && int32_t(last-retired)>0;
         if (pending && !was_pending) last_gpu_progress=now;
         was_pending=pending;
         uint64_t gpu_s=(now-last_gpu_progress)/1000000000ull;
         uint64_t cpu_s=(now-last_return)/1000000000ull;
         bool busy=entered!=returned;
         const char *state=read_errno ? "read-error" :
             pending ? (gpu_s>=15 ? "gpu-no-progress" : "gpu-pending") :
             busy ? (cpu_s>=15 ? "submit-no-return" : "submit-in-progress") : "queue-drained";
         bool changed=strcmp(state,previous)!=0;
         bool error_changed=failures!=prev_failures || timeouts!=prev_timeouts ||
             errors!=prev_errors || reset!=prev_reset;
         if (!last_log || ((changed || error_changed) && now-last_log>=3000000000ull) ||
             now-last_log>=(pending || busy ? 5000000000ull : 15000000000ull)) {
            __android_log_print(ANDROID_LOG_INFO,"RE9KGSL",
               "ctx=%u state=%s entered=%u returned=%u gpu_submits=%u last=%u consumed=%u retired=%u pending_ts=%u inflight=%u gpu_quiet_s=%llu submit_quiet_s=%llu submit_fail=%u vk_error=%d submit_errno=%d wait_timeout=%u wait_error=%u reset=%u read_errno=%d consumed_errno=%d",
               queue->msm_queue_id,state,entered,returned,accepted,last,consumed,retired,
               pending ? last-retired : 0,entered-returned,
               (unsigned long long)gpu_s,(unsigned long long)cpu_s,
               failures,mon.last_error.load(),mon.submit_errno.load(),timeouts,errors,
               reset,read_errno,consumed_errno);
            previous=state;
            last_log=now;
            prev_failures=failures;
            prev_timeouts=timeouts;
            prev_errors=errors;
            prev_reset=reset;
         }
         prev_entered=entered;
         prev_return=returned;
      }
      if (!mon.stop.load(std::memory_order_relaxed)) usleep(1000000);
   }
   return nullptr;
}

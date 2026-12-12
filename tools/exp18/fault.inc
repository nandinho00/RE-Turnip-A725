static void
re9_log_fault_report(tu_device *device,unsigned ctx)
{
   // At most one report per active failure burst. Never read GPU_RESET_STAT
   // here because it clears the state observed by the normal driver path.
   static std::atomic<unsigned> reports{0};
   if (reports.fetch_add(1,std::memory_order_relaxed)>=2) return;
   kgsl_fault_report report{};
   report.context_id=ctx;
   if (ioctl(device->fd,IOCTL_KGSL_GET_FAULT_REPORT,&report)!=0) {
      __android_log_print(ANDROID_LOG_INFO,"RE9KGSL","fault-report ctx=%u unavailable errno=%d",ctx,errno);
      return;
   }
   kgsl_fault types[KGSL_FAULT_TYPE_MAX]{};
   if (!report.faultnents || report.faultnents>KGSL_FAULT_TYPE_MAX) {
      __android_log_print(ANDROID_LOG_INFO,"RE9KGSL","fault-report ctx=%u types=%u",ctx,report.faultnents);
      return;
   }
   report.faultlist=reinterpret_cast<uintptr_t>(types);
   report.faultsize=sizeof(types[0]);
   const unsigned count=report.faultnents;
   if (ioctl(device->fd,IOCTL_KGSL_GET_FAULT_REPORT,&report)!=0) {
      __android_log_print(ANDROID_LOG_INFO,"RE9KGSL","fault-report-detail ctx=%u errno=%d",ctx,errno);
      return;
   }
   for (unsigned i=0;i<count;i++) {
      if (types[i].type!=KGSL_FAULT_TYPE_PAGEFAULT || !types[i].count) continue;
      kgsl_pagefault_report entries[8]{};
      // Avoid depending on an undocumented partial-list behavior in KGSL.
      if (types[i].count>8) {
         __android_log_print(ANDROID_LOG_INFO,"RE9KGSL","fault-page-count ctx=%u count=%u",ctx,types[i].count);
         return;
      }
      const unsigned n=types[i].count;
      types[i].fault=reinterpret_cast<uintptr_t>(entries);
      types[i].size=sizeof(entries[0]);
      if (ioctl(device->fd,IOCTL_KGSL_GET_FAULT_REPORT,&report)!=0) {
         __android_log_print(ANDROID_LOG_INFO,"RE9KGSL","fault-page-detail ctx=%u errno=%d",ctx,errno);
         return;
      }
      for (unsigned j=0;j<n && j<types[i].count;j++)
         __android_log_print(ANDROID_LOG_ERROR,"RE9KGSL","fault-page ctx=%u address=%016llx flags=%x",
                              ctx,(unsigned long long)entries[j].fault_addr,entries[j].fault_type);
      return;
   }
   __android_log_print(ANDROID_LOG_INFO,"RE9KGSL","fault-report ctx=%u no-pagefault-listed",ctx);
}


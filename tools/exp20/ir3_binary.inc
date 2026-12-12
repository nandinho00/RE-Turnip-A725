   // This runs after variant creation or deserialization. v->ir is
   // deliberately gone at this point. Decode only the resident binary.
   if (re9_audit)
      __android_log_print(ANDROID_LOG_INFO,"RE9EXP20",
         "ir3-selected original=%016llx instrlen=%u compiled=%u",
         (unsigned long long)re9_original,v->instrlen,re9_compiled);
   if (re9_original==UINT64_C(0x9491a5106b7f9d48) && v->bin &&
       v->info.sizedwords && v->info.sizedwords<=256 &&
       v->info.sizedwords<=v->info.size/sizeof(uint32_t)) {
      static std::atomic<unsigned> reports{0};
      if (reports.fetch_add(1,std::memory_order_relaxed)<4) {
         char *disassembly=nullptr;
         size_t bytes=0;
         FILE *stream=open_memstream(&disassembly,&bytes);
         if (stream) {
            struct isa_decode_options options={};
            options.gpu_id=dev->compiler->gen*100;
            options.show_errors=true;
            options.branch_labels=true;
            ir3_isa_disasm(v->bin,v->info.sizedwords*sizeof(uint32_t),stream,&options);
            fclose(stream);
            char *cursor=disassembly, *line;
            unsigned lines=0;
            while (cursor && (line=strsep(&cursor,"\n")) && lines<48) {
               ++lines;
               __android_log_print(ANDROID_LOG_INFO,"RE9IR3","suspect instruction=%s",line);
            }
            free(disassembly);
         }
      }
   }

   if (re9_original==UINT64_C(0x9491a5106b7f9d48) && v->bin && v->instrlen<=32) {
      static std::atomic<unsigned> native_reports{0};
      if (native_reports.fetch_add(1,std::memory_order_relaxed)<4) {
         char *disassembly=nullptr;
         size_t bytes=0;
         FILE *stream=open_memstream(&disassembly,&bytes);
         if (stream) {
            ir3_shader_disasm(const_cast<ir3_shader_variant *>(v),v->bin,stream);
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

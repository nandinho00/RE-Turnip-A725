// Only the observed transformed producer (or its DXIL label), at most two
// bodies. Chunked hex keeps each Android log record below logcat's limit.
static void dump_visibility_producer(const VkShaderModuleCreateInfo *info,uint64_t h,
                                     const char *dxil,const WriterIndices &indices)
{
    constexpr uint64_t observed=0xa364b03f109a0ac2ull;
    if (h!=observed && (!dxil || strcmp(dxil,"07e43d096e42a457"))) return;
    static std::array<uint64_t,2> dumped{};
    auto entry=std::find(dumped.begin(),dumped.end(),uint64_t(0));
    if (entry==dumped.end() || std::find(dumped.begin(),dumped.end(),h)!=dumped.end()) return;
    *entry=h;
    constexpr size_t limit=96*1024, chunk=384;
    if (info->codeSize>limit) {
        __android_log_print(ANDROID_LOG_INFO,"RE9SPV","producer too-large hash=%016" PRIx64 " size=%zu",h,info->codeSize);
        return;
    }
    __android_log_print(ANDROID_LOG_INFO,"RE9SPV","producer hash=%016" PRIx64 " size=%zu slots=%u",h,info->codeSize,indices.count);
    for (unsigned i=0;i<indices.count;i++)
        __android_log_print(ANDROID_LOG_INFO,"RE9SPV","write-slot hash=%016" PRIx64 " word=%d bias=%u",
                            h,indices.slots[i].word,indices.slots[i].bias);
    static constexpr char hex[]="0123456789abcdef";
    const auto data=reinterpret_cast<const uint8_t *>(info->pCode);
    for (size_t off=0;off<info->codeSize;off+=chunk) {
        char line[chunk*2+1];
        const size_t n=std::min(chunk,info->codeSize-off);
        for (size_t i=0;i<n;i++) {
            line[2*i]=hex[data[off+i]>>4];
            line[2*i+1]=hex[data[off+i]&15];
        }
        line[2*n]=0;
        __android_log_print(ANDROID_LOG_INFO,"RE9SPV","chunk %016" PRIx64 " %zu %s",h,off,line);
    }
}

struct ProducerInfo {
    const char *dxil{};
    bool physical_write{}, atomic64{}, cas32{};
    bool emitted{};
};
static std::unordered_map<uint64_t,ProducerInfo> producers;
static unsigned producer_lines;

static ProducerInfo producer_info(const VkShaderModuleCreateInfo *info)
{
    ProducerInfo out;
    const size_t count=info->codeSize/4;
    if (count<5 || info->pCode[0]!=SpvMagicNumber || !info->pCode[3] || info->pCode[3]>65536)
        return out;
    struct Type { bool physical{}, int64{}; unsigned pointee{}; };
    std::vector<Type> types(info->pCode[3]);
    std::vector<unsigned> value_type(types.size());
    auto valid=[&](uint32_t id){return id<types.size();};
    for (size_t i=5;i<count;) {
        const auto *w=info->pCode+i;
        const size_t n=w[0]>>16;
        if (!n || n>count-i) break;
        i+=n;
        const auto op=SpvOp(w[0]&0xffff);
        if (op==SpvOpString && n>=3) {
            const char *label=reinterpret_cast<const char *>(w+2);
            const size_t bytes=(n-2)*4;
            if (bytes>=22 && !memcmp(label+16,".dxil",6))
                for (unsigned j=0;j<4;j++)
                    if (!memcmp(label,targets[j].dxil,16)) out.dxil=targets[j].dxil;
        }
        if (op==SpvOpTypeInt && n==4 && valid(w[1])) types[w[1]].int64=w[2]==64;
        if (op==SpvOpTypePointer && n==4 && valid(w[1]))
            types[w[1]]={w[2]==SpvStorageClassPhysicalStorageBuffer,false,w[3]};
        if (n>=3 && valid(w[1]) && valid(w[2])) {
            switch (op) {
            case SpvOpVariable:
            case SpvOpLoad:
            case SpvOpConvertUToPtr:
            case SpvOpAccessChain:
            case SpvOpInBoundsAccessChain:
            case SpvOpPtrAccessChain:
            case SpvOpInBoundsPtrAccessChain:
            case SpvOpFunctionParameter:
            case SpvOpCopyObject:
            case SpvOpBitcast:
            case SpvOpPhi:
            case SpvOpSelect:
                value_type[w[2]]=w[1];
                break;
            default:
                break;
            }
        }
        uint32_t destination=0;
        bool atomic=false;
        if ((op==SpvOpStore || op==SpvOpCopyMemory || op==SpvOpCopyMemorySized ||
             op==SpvOpAtomicStore) && n>=3) {
            destination=w[1];
            atomic=op==SpvOpAtomicStore;
        } else if (op>=SpvOpAtomicExchange && op<=SpvOpAtomicXor && n>=4) {
            destination=w[3];
            atomic=true;
        }
        if (op==SpvOpAtomicLoad && n>=6 && valid(w[1]))
            out.atomic64|=types[w[1]].int64;
        if (destination && valid(destination)) {
            const auto &ptr=types[value_type[destination]];
            out.physical_write|=ptr.physical;
            const bool int64=(valid(ptr.pointee) && types[ptr.pointee].int64) ||
                             (atomic && op!=SpvOpAtomicStore && valid(w[1]) && types[w[1]].int64);
            out.atomic64|=atomic && int64;
            out.cas32|=atomic && !int64 && op==SpvOpAtomicCompareExchange;
        }
    }
    return out;
}

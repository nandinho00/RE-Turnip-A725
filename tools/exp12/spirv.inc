struct Index {
    int word = -2; // -2 unknown, -1 constant, otherwise a push-constant dword.
    uint32_t bias = 0;
};

struct WriterIndices {
    std::array<Index, 8> slots{};
    unsigned count = 0;
};

static WriterIndices inspect_writers(const VkShaderModuleCreateInfo *info)
{
    struct Node {
        Index index;
        uint32_t set = UINT32_MAX, binding = UINT32_MAX;
        uint8_t pointer = 0; // 1: root constants, 2: descriptor array, 3: element
    };
    WriterIndices result;
    const auto words = info->codeSize / 4;
    if (words < 5 || info->pCode[0] != SpvMagicNumber ||
        info->pCode[3] == 0 || info->pCode[3] > 65536)
        return result;
    std::vector<Node> ids(info->pCode[3]);
    Node invalid;
    auto id = [&](uint32_t n) -> Node & { return n < ids.size() ? ids[n] : invalid; };
    auto visit = [&](auto fn) {
        for (size_t offset=5; offset<words;) {
            const uint32_t *w=info->pCode+offset;
            size_t n=w[0] >> 16;
            if (!n || n>words-offset) break;
            fn(SpvOp(w[0]&0xffff),w,n);
            offset+=n;
        }
    };
    visit([&](SpvOp op,const uint32_t *w,size_t n) {
        if (op != SpvOpDecorate || n<4) return;
        if (w[2]==SpvDecorationDescriptorSet) id(w[1]).set=w[3];
        if (w[2]==SpvDecorationBinding) id(w[1]).binding=w[3];
    });
    visit([&](SpvOp op,const uint32_t *w,size_t n) {
        if (op==SpvOpVariable && n>=4) {
            auto &out=id(w[2]);
            if (w[3]==SpvStorageClassPushConstant) out.pointer=1;
            if (out.set==2 && out.binding==0 &&
                (w[3]==SpvStorageClassStorageBuffer || w[3]==SpvStorageClassUniform))
                out.pointer=2;
        } else if (op==SpvOpConstant && n==4) {
            id(w[2]).index={-1,w[3]};
        } else if ((op==SpvOpAccessChain || op==SpvOpInBoundsAccessChain ||
                    op==SpvOpPtrAccessChain || op==SpvOpInBoundsPtrAccessChain) && n>=5) {
            auto base=id(w[3]);
            if (base.pointer==2) {
                base.pointer=3;
                base.index=id(w[4]).index;
            } else if (base.pointer==1) {
                auto at=id(w[4]).index;
                base.index=(n==5 && at.word==-1 && at.bias<32) ?
                    Index{int(at.bias),0} : Index{};
            }
            id(w[2])=base;
        } else if ((op==SpvOpLoad || op==SpvOpCopyObject || op==SpvOpBitcast ||
                    op==SpvOpUConvert || op==SpvOpSConvert) && n>=4) {
            auto in=id(w[3]);
            if (op==SpvOpLoad && in.pointer!=1) in={};
            id(w[2])=in;
        } else if (op==SpvOpIAdd && n>=5) {
            auto a=id(w[3]).index, b=id(w[4]).index;
            if (a.word==-1) std::swap(a,b);
            if (a.word>=-1 && b.word==-1) id(w[2]).index={a.word,a.bias+b.bias};
        }

        uint32_t destination=0;
        if ((op==SpvOpStore || op==SpvOpCopyMemory || op==SpvOpCopyMemorySized ||
             op==SpvOpAtomicStore || op==SpvOpAtomicFlagClear) && n>=3)
            destination=w[1];
        if ((op>=SpvOpAtomicExchange && op<=SpvOpAtomicXor) && n>=4)
            destination=w[3];
        const auto &ptr=id(destination);
        if (!destination || ptr.pointer!=3 || ptr.index.word < -1) return;
        for (unsigned i=0; i<result.count; ++i)
            if (result.slots[i].word==ptr.index.word && result.slots[i].bias==ptr.index.bias) return;
        if (result.count<result.slots.size()) result.slots[result.count++]=ptr.index;
    });
    return result;
}

struct WriterModule {
    Target target;
    WriterIndices indices;
};
static std::unordered_map<uint64_t, WriterModule> writer_modules;

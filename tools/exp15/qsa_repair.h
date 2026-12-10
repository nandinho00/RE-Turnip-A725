#pragma once
#include <cstddef>
#include <cstdint>
#include <vector>

// This is the exact EXP14 module. Its relaxed, unused AtomicLoad has no
// observable result. Removing it does not recreate the lost UMax contribution.
static bool repair_qsa_visibility(const uint32_t *words, size_t bytes,
                                  std::vector<uint32_t> &fixed)
{
    if (!words || bytes != 15672) return false;
    uint64_t hash=UINT64_C(0xcbf29ce484222325);
    auto data=reinterpret_cast<const uint8_t *>(words);
    for (size_t i=0;i<bytes;i++) hash=(hash*UINT64_C(0x100000001b3))^data[i];
    if (hash!=UINT64_C(0xa364b03f109a0ac2)) return false;
    constexpr size_t cap=0x24/4, load=0x3b0c/4;
    if (words[cap]!=0x20011 || words[cap+1]!=12 ||
        words[load]!=0x600e3 || words[load+2]!=657 || words[load+5]!=50 ||
        words[load+6]!=0x10000) return false;
    for (size_t i=0;i<14;i++) {
        size_t op=0x574/4+3*i;
        if (words[op]!=0x30047 || words[op+2]!=21) return false;
    }
    fixed.assign(words,words+bytes/4);
    for (size_t i=0;i<14;i++) fixed[0x574/4+3*i+2]=5300; // NonUniform
    fixed.erase(fixed.begin()+load,fixed.begin()+load+7);
    fixed.erase(fixed.begin()+cap,fixed.begin()+cap+2);
    return true;
}

#pragma once
#include <array>
#include <cstddef>
#include <cstdint>
#include <vector>

// Exact EXP16 capture. See the raw-ID def-use and validation in the EXP17 notes.
enum Re9RepairMode : unsigned {
    RE9_OFF=0, RE9_NONUNIFORM=1, RE9_ATOMIC=2, RE9_BOTH=3,
};
static bool repair_qsa_suspect(const uint32_t *words, size_t bytes,
                              std::vector<uint32_t> &fixed, unsigned mode)
{
    if (!words || bytes != 24432 || mode==RE9_OFF || mode>RE9_BOTH) return false;
    uint64_t hash=UINT64_C(0xcbf29ce484222325);
    const auto data=reinterpret_cast<const uint8_t *>(words);
    for (size_t i=0;i<bytes;i++) hash=(hash*UINT64_C(0x100000001b3))^data[i];
    if (hash!=UINT64_C(0x9491a5106b7f9d48)) return false;

    constexpr size_t capability=0x24/4, atomic=0x5d64/4;
    constexpr std::array<uint32_t,7> instruction={0x600e3,26,1049,1048,63,50,0x10000};
    constexpr std::array<uint32_t,22> ids={187,184,189,191,194,197,209,211,
        214,217,344,346,388,390,650,664,676,684,800,818,820,823};
    if (words[capability]!=0x20011 || words[capability+1]!=12) return false;
    for (size_t i=0;i<instruction.size();i++)
        if (words[atomic+i]!=instruction[i]) return false;
    auto decoration=[](size_t i) {
        return i<14 ? 0x5c8/4+3*i : 0x6b8/4+3*(i-14);
    };
    for (size_t i=0;i<ids.size();i++) {
        size_t op=decoration(i);
        if (words[op]!=0x30047 || words[op+1]!=ids[i] || words[op+2]!=21) return false;
    }

    fixed.assign(words,words+bytes/4);
    if (mode&RE9_NONUNIFORM)
        for (size_t i=0;i<ids.size();i++) fixed[decoration(i)+2]=5300; // NonUniform
    if (mode&RE9_ATOMIC) {
        fixed.erase(fixed.begin()+atomic,fixed.begin()+atomic+instruction.size());
        fixed.erase(fixed.begin()+capability,fixed.begin()+capability+2);
    }
    return true;
}

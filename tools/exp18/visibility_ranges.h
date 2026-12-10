#pragma once
#include <algorithm>
#include <cstdint>
#include <limits>

// One canonical list/output range for two intersecting 8-byte views in the
// same allocation *lifetime*. The caller must establish the producer epoch.
struct Re9VisibilityView {
    uint64_t allocation, offset, size;
};
struct Re9VisibilityLayout {
    uint64_t start, cells, first_bias, second_bias, intersection_cells;
};
static inline bool re9_visibility_layout(Re9VisibilityView a, Re9VisibilityView b,
                                         Re9VisibilityLayout &layout)
{
    constexpr uint64_t max=std::numeric_limits<uint64_t>::max();
    if (!a.allocation || a.allocation!=b.allocation || !a.size || !b.size ||
        ((a.offset|b.offset|a.size|b.size)&7) ||
        a.size>max-a.offset || b.size>max-b.offset)
        return false;
    const auto begin=std::min(a.offset,b.offset);
    const auto intersect_begin=std::max(a.offset,b.offset);
    const auto end_a=a.offset+a.size, end_b=b.offset+b.size;
    const auto intersect_end=std::min(end_a,end_b);
    if (intersect_begin>=intersect_end) return false;
    const auto end=std::max(end_a,end_b);
    // The paired shaders compute byte addresses in unsigned 32-bit arithmetic.
    if (end-begin>std::numeric_limits<uint32_t>::max()) return false;
    layout={begin,(end-begin)/8,(a.offset-begin)/8,(b.offset-begin)/8,
            (intersect_end-intersect_begin)/8};
    return true;
}

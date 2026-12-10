#pragma once
#include "../exp18/visibility_ranges.h"
#include <array>

struct Re9VisibilityScratch {
    Re9VisibilityLayout layout;
    uint32_t bytes;
    uint32_t heads_bytes;
    std::array<uint32_t,4> initial_header;
    std::array<uint32_t,2> first_view, second_view;
};

// Prepared only for two overlapping producer views in one proven epoch.
// A caller must provide the device's descriptor/storage range limit and
// enforce the synchronization between initialization, producers and resolve.
static inline bool re9_visibility_scratch(Re9VisibilityView a, Re9VisibilityView b,
                                          uint32_t capacity, uint64_t storage_limit,
                                          Re9VisibilityScratch &scratch)
{
    Re9VisibilityLayout range{};
    if (!capacity || !re9_visibility_layout(a,b,range))
        return false;
    const uint64_t heads=range.cells*4;
    const uint64_t bytes=16+heads+uint64_t(capacity)*12;
    if (bytes>storage_limit || bytes>std::numeric_limits<uint32_t>::max() ||
        range.cells*8>storage_limit)
        return false;
    scratch={range,uint32_t(bytes),uint32_t(heads),
             {0,0,uint32_t(range.cells),capacity},
             {uint32_t(range.first_bias),uint32_t(a.size/8)},
             {uint32_t(range.second_bias),uint32_t(b.size/8)}};
    return true;
}

// Test layout: alloc count, overflow flag, heads, packed output, node pool.
RWByteAddressBuffer state : register(u0);
static const uint cell_count = 64;
static const uint node_capacity = 4096;
static const uint heads = 8;
static const uint output_base = heads + 4 * cell_count;
static const uint nodes = output_base + 8 * cell_count;
static const uint end_of_list = 0xffffffff;

void append_visibility(uint cell, uint2 candidate)
{
    uint node;
    state.InterlockedAdd(0, 1, node);
    if (node >= node_capacity)
    {
        uint unused;
        state.InterlockedOr(4, 1, unused);
        return;
    }

    uint previous;
    state.InterlockedExchange(heads + 4 * cell, node, previous);
    // Only the owner writes this record. No producer traverses the list.
    // The consumer must wait for shader writes from all producer stages.
    state.Store3(nodes + 12 * node, uint3(candidate, previous));
}

#if defined(VISIBILITY_RESOLVE)
[numthreads(64, 1, 1)]
void main(uint3 id : SV_DispatchThreadID)
{
    if (state.Load(4))
        return;

    uint address = output_base + 8 * id.x;
    uint2 highest = state.Load2(address);
    uint node = state.Load(heads + 4 * id.x);
    while (node != end_of_list)
    {
        uint3 entry = state.Load3(nodes + 12 * node);
        if (entry.y > highest.y || (entry.y == highest.y && entry.x > highest.x))
            highest = entry.xy;
        node = entry.z;
    }
    state.Store2(address, highest);
}
#elif defined(VISIBILITY_PIXEL)
void main(float4 position : SV_Position, nointerpolation uint meshlet : MESHLET_ID)
{
    uint cell = (uint(position.x) + 4 * uint(position.y)) % cell_count;
    append_visibility(cell, uint2(meshlet, asuint(position.z)));
}
#else
[numthreads(64, 1, 1)]
void main(uint3 id : SV_DispatchThreadID)
{
    uint index = id.x;
    uint cell = (index >> 1) % (cell_count - 1);
    uint2 pair = (index & 1) ? uint2(0, 2) : uint2(0xffffffff, 1);
    append_visibility(cell, pair);
}
#endif

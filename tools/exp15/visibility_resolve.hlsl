// Uses the same list and unsigned 64-bit ordering as visibility_umax.hlsl.
// The host binds the exact consumer range as visibility and supplies barriers.
[[vk::binding(0, 3)]] ByteAddressBuffer scratch;
[[vk::binding(1, 3)]] RWByteAddressBuffer visibility;

[numthreads(64, 1, 1)]
void main(uint3 id : SV_DispatchThreadID)
{
    const uint cells = scratch.Load(8);
    if (id.x >= cells || scratch.Load(4))
        return;

    uint node = scratch.Load(16 + id.x * 4);
    if (node == 0xffffffff)
        return;

    const uint address = id.x * 8;
    const uint2 initial = visibility.Load2(address);
    uint2 highest = initial;
    while (node != 0xffffffff)
    {
        uint3 entry = scratch.Load3(16 + cells * 4 + node * 12);
        if (entry.y > highest.y || (entry.y == highest.y && entry.x > highest.x))
            highest = entry.xy;
        node = entry.z;
    }
    if (any(highest != initial))
        visibility.Store2(address, highest);
}

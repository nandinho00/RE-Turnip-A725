// Encoded cell domain: (0x5a5aa5a5, 0xcafebabe ^ key).
// All accesses to a cell use the same immutable mapping.
RWByteAddressBuffer cells : register(u0);

uint encode(uint2 value)
{
    return value.y ^ 0xcafebabeu;
}

uint2 decode(uint key)
{
    return uint2(0x5a5aa5a5u, 0xcafebabeu ^ key);
}

// Valid only for values in the domain. The 32-bit CAS is the linearization point.
uint2 compare_exchange_encoded(uint address, uint2 expected, uint2 update)
{
    uint old;
    cells.InterlockedCompareExchange(address, encode(expected), encode(update), old);
    return decode(old);
}

[numthreads(64, 1, 1)]
void main(uint3 id : SV_DispatchThreadID)
{
    uint2 old = compare_exchange_encoded(0, decode(0), decode(id.x + 1));
    uint2 mismatch = compare_exchange_encoded(4, decode(1), decode(2));
    uint output_offset = 8 + 16 * id.x;
    cells.Store4(output_offset, uint4(old, mismatch));
}

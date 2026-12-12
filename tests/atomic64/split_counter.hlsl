// Two uint32 words form an accumulator observed only after dispatch completion.
RWByteAddressBuffer counter : register(u0);

[numthreads(64, 1, 1)]
void main(uint3 id : SV_DispatchThreadID)
{
    uint low = 0xfffffff0u + (id.x & 15u);
    uint high = id.x & 3u;
    uint previousLow;
    counter.InterlockedAdd(0, low, previousLow);
    uint carry = uint(previousLow + low < previousLow);
    uint ignored;
    counter.InterlockedAdd(4, high + carry, ignored);
}

// The host publishes immutable stride-8 candidates before dispatch.
// At offset 0 the only mutable value is their current winning index.
RWByteAddressBuffer state : register(u0);

static const uint candidate_count = 4096;

uint2 candidate_at(uint key)
{
    return state.Load2(8 + 8 * key);
}

void update_max(uint key)
{
    const uint2 candidate = candidate_at(key);
    uint observed;
    state.InterlockedOr(0, 0, observed);

    // A failed CAS can only observe a strictly larger pair than the one
    // previously read. Each successful CAS advances the maximum.
    for (uint step = 0; step <= candidate_count; ++step)
    {
        if (observed > candidate_count)
            break;

        const uint2 current = candidate_at(observed);
        if (candidate.y < current.y || (candidate.y == current.y && candidate.x <= current.x))
            return;

        uint prior;
        state.InterlockedCompareExchange(0, observed, key, prior);
        if (prior == observed)
            return;

        observed = prior;
    }

    // Report invariant violations without spinning indefinitely.
    uint ignored;
    state.InterlockedOr(4, 1, ignored);
}

[numthreads(64, 1, 1)]
void main(uint3 id : SV_DispatchThreadID)
{
    update_max(id.x + 1);
}

// Diagnostic only. Native commands and return codes are unchanged.
static bool contract_enabled()
{
    static const bool enabled=[] {
        char value[PROP_VALUE_MAX]{};
        __system_property_get("debug.re9vis.contract",value);
        return !strcmp(value,"1");
    }();
    return enabled;
}

struct ContractEvent {
    Region source{}, destination{};
    uint64_t order{}, shader{}, src_stages{}, dst_stages{}, src_access{}, dst_access{};
    const char *op{};
    bool rendering{};
};

static uint64_t contract_generation, contract_submission;
static unsigned contract_lines, contract_barriers;
static uint64_t contract_serial;
struct ContractRecord { uint64_t serial; ContractEvent event; };
static std::array<ContractRecord,32768> contract_ring;

static void contract_add(Command &cmd, ContractEvent e)
{
    if (!contract_enabled()) return;
    if (cmd.contract.size()>=256) {
        cmd.contract_overflow=true;
        return;
    }
    ++contract_serial;
    contract_ring[contract_serial%contract_ring.size()]={contract_serial,e};
    cmd.contract.push_back(contract_serial);
}

static void contract_submit(const Command &cmd, uint64_t cb, uint32_t queue,
                            uint32_t timestamp, uint64_t submission, uint32_t index)
{
    if (!contract_enabled() || contract_lines>=768) return;
    const bool truncated=cmd.contract_overflow || (!cmd.contract.empty() &&
        contract_serial-cmd.contract.front()>=contract_ring.size());
    for (const auto serial:cmd.contract) {
        const auto &entry=contract_ring[serial%contract_ring.size()];
        if (entry.serial!=serial) continue;
        const auto &e=entry.event;
        if (contract_lines>=768) break;
        const bool match=e.shader==targets[4].hash || e.shader==targets[5].hash ||
            e.shader==UINT64_C(0xa364b03f109a0ac2) || e.shader==suspect_shader ||
            observed(e.source) || observed(e.destination) ||
            (cmd.matched && !strcmp(e.op,"global"));
        if (!match) continue;
        if (!strcmp(e.op,"global") || !strcmp(e.op,"buffer-barrier")) {
            if (contract_barriers>=160) continue;
            ++contract_barriers;
        }
        ++contract_lines;
        __android_log_print(ANDROID_LOG_INFO,"RE9CONTRACT",
            "queue=%u ts=%u submit=%" PRIu64 " cb=%" PRIx64 " gen=%" PRIu64
            " index=%u order=%" PRIu64 " op=%s spv=%016" PRIx64
            " src=%" PRIu64 ":%" PRIu64 ":%" PRIu64 " dst=%" PRIu64 ":%" PRIu64 ":%" PRIu64
            " stages=%" PRIx64 "/%" PRIx64 " access=%" PRIx64 "/%" PRIx64 " rendering=%u overflow=%u",
            queue,timestamp,submission,cb,cmd.contract_generation,index,e.order,e.op,e.shader,
            e.source.allocation,e.source.offset,e.source.size,
            e.destination.allocation,e.destination.offset,e.destination.size,
            e.src_stages,e.dst_stages,e.src_access,e.dst_access,e.rendering,truncated);
        if (contract_lines==768)
            __android_log_print(ANDROID_LOG_INFO,"RE9CONTRACT","budget-exhausted");
    }
}

// Always opt-in. Skip uses the same sample path as sample-only, so the
// additional cache drain is shared by the A/B runs.
static unsigned indirect_mode()
{
    static const unsigned mode=[] {
        char prop[PROP_VALUE_MAX]{};
        __system_property_get("debug.re9vis.indirect",prop);
        if (!strcmp(prop,"sample")) return 1u;
        if (!strcmp(prop,"skip")) return 2u;
        return 0u;
    }();
    return mode;
}

static bool suspect_indirect_args(VkCommandBuffer cb,VkBuffer b,VkDeviceSize offset)
{
    LOCK;
    auto command=commands.find(key(cb));
    if (command==commands.end()) return false;
    auto pipeline=pipelines.find(command->second.compute);
    if (pipeline==pipelines.end() || pipeline->second->hash!=suspect_shader) return false;
    const unsigned mode=indirect_mode();
    if (!mode) return false;
    auto native=tu_cmd_buffer_from_handle(cb);
    if (native->vk.level!=VK_COMMAND_BUFFER_LEVEL_PRIMARY || native->state.pass ||
        (native->usage_flags&VK_COMMAND_BUFFER_USAGE_SIMULTANEOUS_USE_BIT) ||
        (native->vk.pool->flags&VK_COMMAND_POOL_CREATE_PROTECTED_BIT) ||
        strcmp(native->device->instance->knl->name,"kgsl") ||
        static_cast<uint32_t>(native->device->physical_device->dev_id.chip_id)!=0x07030002u)
        return false;
    if (!command->second.indirect_snapshot) {
        Region range=region_of({key(b),offset,12,0});
        if (range.memory) {
            // Retain only recent commands that plausibly wrote the exact
            // argument window via a transfer. A compute writer may not
            // have a trackable descriptor expression.
            static unsigned history_logs;
            if (history_logs<4) {
                ++history_logs;
                const auto first=history_serial>=history.size() ? history_serial-history.size()+1 : 1;
                unsigned found=0;
                for (auto n=history_serial;n>=first && found<4;--n) {
                    const auto &entry=history[n%history.size()];
                    if (entry.event.serial!=n || !strcmp(entry.event.op,"buffer-barrier")) continue;
                    const auto &write=!strcmp(entry.event.op,"copy") ? entry.destination : entry.source;
                    if (!overlap(range,write)) continue;
                    ++found;
                    log("indirect-transfer writer=%s cmd=%" PRIx64 " order=%" PRIu64
                        " memory_offset=%" PRIu64 " size=%" PRIu64,
                        entry.event.op,entry.event.cmd,entry.order,write.offset,write.size);
                }
            }
            snapshot_before_dispatch(cb,command->second,range,true);
        }
    }
    if (mode==2) {
        static unsigned skipped;
        if (skipped<24) {
            ++skipped;
            log("ablation-suspect spv=%016" PRIx64 " cmd=%" PRIx64 " offset=%" PRIu64 " sampled=%u",
                suspect_shader,key(cb),offset,command->second.indirect_snapshot!=0);
        }
        return true;
    }
    return false;
}

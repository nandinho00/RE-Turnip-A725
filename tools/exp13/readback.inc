// Eight disjoint 128-byte windows, at most eight command buffer recordings.
static constexpr unsigned window_count=8, window_elements=16;
static constexpr unsigned window_bytes=window_elements*sizeof(uint64_t);
struct Snapshot {
    tu_device *device{};
    tu_bo *source{}, *staging{};
    tu_queue *queue{};
    uint64_t order{};
    uint32_t fence{};
    bool submitted{}, finished{}, reused{};
    std::array<uint64_t,window_count> offsets{};
};
static std::array<Snapshot,8> snapshots;

static bool skip_visibility()
{
    static const bool enabled=[] {
        const char *value=getenv("TU_RE9_VIS_SKIP");
        if (value && !strcmp(value,"1")) return true;
#ifdef __ANDROID__
        char property[PROP_VALUE_MAX]{};
        return __system_property_get("debug.re9vis.skip",property)>0 && !strcmp(property,"1");
#else
        return false;
#endif
    }();
    return enabled;
}

static void snapshot_before_dispatch(VkCommandBuffer cb,Command &state,const Region &r)
{
    auto cmd=tu_cmd_buffer_from_handle(cb);
    auto dev=cmd->device;
    if (state.snapshot || !r.address || r.size<window_count*window_bytes ||
        ((r.address|r.size)&7) || cmd->state.pass ||
        cmd->vk.level!=VK_COMMAND_BUFFER_LEVEL_PRIMARY ||
        (cmd->usage_flags&VK_COMMAND_BUFFER_USAGE_SIMULTANEOUS_USE_BIT) ||
        strcmp(dev->instance->knl->name,"kgsl") || fd_dev_gen(&dev->physical_device->dev_id)!=7)
        return;
    auto resource=tu_buffer_from_handle(reinterpret_cast<VkBuffer>(uintptr_t(r.buffer)));
    if ((resource->vk.create_flags&VK_BUFFER_CREATE_SPARSE_BINDING_BIT) ||
        cmd->vk.pool->flags&VK_COMMAND_POOL_CREATE_PROTECTED_BIT ||
        !resource->bo || r.address<resource->bo->iova ||
        r.address-resource->bo->iova>=resource->bo->size ||
        r.size>resource->bo->size-(r.address-resource->bo->iova))
        return;
    auto slot=std::find_if(snapshots.begin(),snapshots.end(),[](const Snapshot &s){return !s.device;});
    if (slot==snapshots.end()) return;
    tu_bo *stage=nullptr;
    if (tu_bo_init_new(dev,&dev->vk.base,&stage,4096,static_cast<tu_bo_alloc_flags>(0),
                      "RE9 visibility readback")!=VK_SUCCESS)
        return;
    if (tu_bo_map(dev,stage,nullptr)!=VK_SUCCESS) {
        tu_bo_finish(dev,stage);
        return;
    }

    slot->device=dev;
    slot->source=tu_bo_get_ref(resource->bo);
    slot->staging=stage;
    slot->order=++trace_order;
    state.snapshot=unsigned(slot-snapshots.begin())+1;
    // CP_MEMCPY is a system-memory read/write. Drain writing engines and
    // clean GPU caches before the first copy, then complete the CP copies
    // before the original dispatch. No commands are inserted in another queue.
    auto &cache=cmd->state.cache;
    cache.flush_bits|=TU_CMD_FLAG_ALL_CLEAN|TU_CMD_FLAG_WAIT_FOR_IDLE;
    tu_cs_emit_wfi(&cmd->cs);
    TU_CALLX(dev,tu_emit_cache_flush)(cmd);
    for (unsigned i=0;i<window_count;i++) {
        const uint64_t offset=((r.size-window_bytes)/8*i/(window_count-1))*8;
        slot->offsets[i]=offset;
        tu_cs_emit_pkt7(&cmd->cs,CP_MEMCPY,5);
        tu_cs_emit(&cmd->cs,window_bytes/4);
        tu_cs_emit_qw(&cmd->cs,r.address+offset);
        tu_cs_emit_qw(&cmd->cs,stage->iova+i*window_bytes);
    }
    tu_cs_emit_wfi(&cmd->cs);
    log("readback-recorded id=%u order=%" PRIu64 " cmd=%" PRIx64 " address=%" PRIx64,
        state.snapshot,slot->order,key(cb),r.address);
}

// Called under the Turnip submit mutex. Poll the retired KGSL timestamp
// without blocking the submitting thread or changing app semaphore waits.
static void poll_snapshot(tu_queue *queue,Snapshot &s)
{
    if (!s.submitted || s.finished || s.queue!=queue) return;
    if (tu_queue_wait_fence(queue,s.fence,0)!=VK_SUCCESS) return;
    s.finished=true;
    if (s.reused) {
        log("readback-discarded order=%" PRIu64 " reason=resubmitted",s.order);
        return;
    }
    if (s.staging->cached_non_coherent)
        tu_bo_sync_cache(s.device,s.staging,0,window_count*window_bytes,TU_MEM_SYNC_CACHE_FROM_GPU);
    unsigned zero=0, ones=0, other=0;
    uint64_t examples[3]{};
    for (unsigned j=0;j<window_count*window_elements;j++) {
        uint64_t value;
        memcpy(&value,static_cast<const uint8_t *>(s.staging->map)+8*j,8);
        if (value==0) ++zero;
        else if (value==UINT64_MAX) ++ones;
        else {
            if (other<3) examples[other]=value;
            ++other;
        }
    }
    log("readback order=%" PRIu64 " fence=%u windows=%u zero=%u all_ones=%u other=%u examples=%" PRIx64 "/%" PRIx64 "/%" PRIx64,
        s.order,s.fence,window_count,zero,ones,other,examples[0],examples[1],examples[2]);
}

void tu_re9_readback_submit(tu_queue *queue,const vk_queue_submit *submit,bool issued)
{
    std::lock_guard<std::mutex> guard(mutex);
    if (!issued) {
        for (auto &s:snapshots) poll_snapshot(queue,s);
        return;
    }
    for (uint32_t i=0;i<submit->command_buffer_count;i++) {
        auto state=commands.find(key(vk_command_buffer_to_handle(submit->command_buffers[i])));
        if (state==commands.end() || !state->second.snapshot) continue;
        auto &s=snapshots[state->second.snapshot-1];
        if (s.device!=queue->device || s.finished) continue;
        if (s.submitted) { s.reused=true; continue; }
        s.submitted=true;
        s.queue=queue;
        s.fence=queue->fence;
        log("readback-submitted id=%u order=%" PRIu64 " queue=%u fence=%u",
            state->second.snapshot,s.order,queue->msm_queue_id,s.fence);
    }
    for (auto &s:snapshots) poll_snapshot(queue,s);
}

static void release_snapshots(tu_device *device)
{
    for (auto &s:snapshots) {
        if (s.device!=device) continue;
        if (s.queue) poll_snapshot(s.queue,s);
        tu_bo_finish(device,s.staging);
        tu_bo_finish(device,s.source);
        s={};
    }
}

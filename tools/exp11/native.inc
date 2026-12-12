static std::unordered_map<vk_device *, vk_device_dispatch_table> originals;

static vk_device *trace_device(VkDevice h) { return vk_device_from_handle(h); }
static vk_device *trace_device(VkCommandBuffer h) { return vk_command_buffer_from_handle(h)->base.device; }
static vk_device *trace_device(VkQueue h) { return vk_queue_from_handle(h)->base.device; }

VKAPI_ATTR static void VKAPI_CALL trace_destroy(VkDevice h, const VkAllocationCallbacks *allocator)
{
    PFN_vkDestroyDevice destroy;
    {
        std::lock_guard<std::mutex> guard(mutex);
        auto i = originals.find(trace_device(h));
        destroy = i->second.DestroyDevice;
        trace_device(h)->dispatch_table = i->second;
        originals.erase(i);
    }
    destroy(h,allocator);
}

#define NATIVE(name, h) ([&] { \
    std::lock_guard<std::mutex> guard(mutex); \
    return originals.at(trace_device(h)).name; \
}())

VKFN(void, CmdBindDescriptorSets2, VkCommandBuffer c, const VkBindDescriptorSetsInfo *info)
{
    NEXT(CmdBindDescriptorSets2,c); next(c,info);
    if (info->firstSet>2 || info->descriptorSetCount<=2-info->firstSet) return;
    LOCK;
    auto i=commands.find(key(c));
    if (i==commands.end()) return;
    auto set=key(info->pDescriptorSets[2-info->firstSet]);
    if (info->stageFlags & VK_SHADER_STAGE_COMPUTE_BIT) { i->second.compute_set=set; i->second.compute_db=0; }
    if (info->stageFlags & VK_SHADER_STAGE_ALL_GRAPHICS) { i->second.graphics_set=set; i->second.graphics_db=0; }
}
VKFN(void, CmdSetDescriptorBufferOffsets2EXT, VkCommandBuffer c, const VkSetDescriptorBufferOffsetsInfoEXT *info)
{
    NEXT(CmdSetDescriptorBufferOffsets2EXT,c); next(c,info);
    if (info->firstSet>2 || info->setCount<=2-info->firstSet || !info->layout) return;
    auto layout=tu_pipeline_layout_from_handle(info->layout);
    if (layout->num_sets<=2 || !layout->set[2].layout || !layout->set[2].layout->binding_count) return;
    const auto &binding=layout->set[2].layout->binding[0];
    auto j=2-info->firstSet;
    auto cmd=tu_cmd_buffer_from_handle(c);
    uint64_t address=cmd->state.descriptor_buffer_iova[info->pBufferIndices[j]]+info->pOffsets[j]+binding.offset;
    LOCK;
    auto i=commands.find(key(c));
    if (i==commands.end()) return;
    if (info->stageFlags & VK_SHADER_STAGE_COMPUTE_BIT) {
        i->second.compute_db=address; i->second.compute_stride=binding.size; i->second.compute_set=0;
    }
    if (info->stageFlags & VK_SHADER_STAGE_ALL_GRAPHICS) {
        i->second.graphics_db=address; i->second.graphics_stride=binding.size; i->second.graphics_set=0;
    }
}
VKFN(void, CmdPushConstants2, VkCommandBuffer c, const VkPushConstantsInfo *info)
{
    NEXT(CmdPushConstants2,c); next(c,info);
    LOCK;
    auto i=commands.find(key(c));
    if (i==commands.end()) return;
    for (uint32_t word=info->offset/4; word<3 && 4*(word+1)<=info->offset+info->size; ++word) {
        uint32_t value;
        memcpy(&value, static_cast<const uint8_t *>(info->pValues)+word*4-info->offset,4);
        if (info->stageFlags & VK_SHADER_STAGE_COMPUTE_BIT) {
            i->second.compute_words[word]=value; i->second.compute_mask|=1u<<word;
        }
        if (info->stageFlags & VK_SHADER_STAGE_FRAGMENT_BIT) {
            i->second.graphics_words[word]=value; i->second.graphics_mask|=1u<<word;
        }
    }
}
VKFN(void, CmdDispatchBase, VkCommandBuffer c, uint32_t bx,uint32_t by,uint32_t bz,uint32_t x,uint32_t y,uint32_t z)
{
    NEXT(CmdDispatchBase,c); work(c,true,"dispatch-base"); next(c,bx,by,bz,x,y,z);
}
VKFN(void, CmdBindResourceHeapEXT, VkCommandBuffer c, const VkBindHeapInfoEXT *info)
{
    NEXT(CmdBindResourceHeapEXT,c); next(c,info);
    LOCK;
    auto i=commands.find(key(c));
    if (i!=commands.end()) {
        i->second.heap_address=info->heapRange.address;
        i->second.heap_size=info->heapRange.size;
    }
}
// INSTALL
void tu_re9_visibility_install(tu_device *device)
{
    LOCK;
    auto &table=device->vk.dispatch_table;
    originals.emplace(&device->vk,table);
    table.DestroyDevice=trace_destroy;
#define HOOK(field, name) if (table.field) table.field=layer_##name
@HOOKS@
#undef HOOK
    log("EXP11 ACTIVE pid=%d gpu=%s descriptor_buffer=%u native_descriptor_heap=%u",
        getpid(),device->physical_device->name,
        device->vk.enabled_extensions.EXT_descriptor_buffer,
        device->vk.enabled_extensions.EXT_descriptor_heap);
}

void tu_re9_visibility_fill(VkCommandBuffer cb, VkDeviceAddress address,
                            VkDeviceSize size, uint32_t value)
{
    LOCK;
    uint64_t buffer=buffer_at(address);
    if (buffer)
        event("fill-address",key(cb),buffer,0,address,value,size);
}
// SUBMIT
VKFN(VkResult, QueueSubmit2, VkQueue queue, uint32_t count, const VkSubmitInfo2 *submits, VkFence fence)
{
    NEXT(QueueSubmit2,queue);
    {
        LOCK;
        for (uint32_t i=0; i<count; ++i) {
            const auto &submit=submits[i];
            bool relevant=false;
            for (uint32_t j=0; j<submit.commandBufferInfoCount; ++j) {
                auto cb=submit.pCommandBufferInfos[j].commandBuffer;
                auto state=commands.find(key(cb));
                if (state==commands.end() || !state->second.matched) continue;
                relevant=true;
                log("submit queue=%" PRIx64 " cmd=%" PRIx64 " batch=%u fence=%" PRIx64,
                    key(queue),key(cb),i,key(fence));
            }
            if (!relevant) continue;
            for (const bool wait : {true,false}) {
                auto n=wait ? submit.waitSemaphoreInfoCount : submit.signalSemaphoreInfoCount;
                auto values=wait ? submit.pWaitSemaphoreInfos : submit.pSignalSemaphoreInfos;
                for (uint32_t j=0; j<n; ++j)
                    log("submit-sync queue=%" PRIx64 " batch=%u %s=%" PRIx64 " value=%" PRIu64 " stages=%" PRIx64,
                        key(queue),i,wait ? "wait" : "signal",key(values[j].semaphore),values[j].value,values[j].stageMask);
            }
        }
    }
    return next(queue,count,submits,fence);
}

#pragma once

#include <array>
#include <vulkan/vulkan.h>

#include "../exp20/visibility_scratch.h"

// The caller supplies compatible set-3 layouts: producer bindings 0/2
// (scratch/view) and resolve bindings 0/1 (scratch/output). Resources and
// descriptor sets remain alive and unchanged through completion of the epoch.
struct Re9VisibilityBuffer {
    VkBuffer buffer;
    VkDeviceSize offset;
    VkDeviceSize bytes;
    uint64_t allocation;
    VkDeviceSize memory_offset;
};

struct Re9VisibilityVulkan {
    PFN_vkUpdateDescriptorSets update;
    PFN_vkCmdPipelineBarrier2 barrier;
    PFN_vkCmdUpdateBuffer upload;
    PFN_vkCmdFillBuffer fill;
    PFN_vkCmdBindPipeline bind_pipeline;
    PFN_vkCmdBindDescriptorSets bind_sets;
    PFN_vkCmdDispatch dispatch;
};

struct Re9VisibilityEpoch {
    Re9VisibilityScratch plan;
    Re9VisibilityBuffer scratch, output;
    std::array<Re9VisibilityBuffer,2> view;
    std::array<VkDescriptorSet,2> producers;
    VkDescriptorSet resolve;
    VkDeviceSize storage_alignment;
    uint32_t compute_group_limit_x;
};

static inline bool re9_visibility_buffer_ok(const Re9VisibilityBuffer &b,
                                            VkDeviceSize bytes, VkDeviceSize alignment)
{
    return b.buffer && b.allocation && alignment && !(b.offset%alignment) &&
           bytes && bytes<=b.bytes && b.offset<=UINT64_MAX-bytes &&
           b.memory_offset<=UINT64_MAX-bytes;
}

static inline bool re9_visibility_epoch_ok(const Re9VisibilityEpoch &e)
{
    const auto &p=e.plan;
    const std::array<Re9VisibilityBuffer,4> buffers={e.scratch,e.output,e.view[0],e.view[1]};
    const std::array<VkDeviceSize,4> sizes={p.bytes,p.layout.cells*8,8,8};
    if (!p.layout.cells || p.layout.cells>UINT32_MAX/8 ||
        p.heads_bytes!=p.layout.cells*4 ||
        p.bytes!=16ull+p.heads_bytes+uint64_t(p.initial_header[3])*12 ||
        p.initial_header[0] || p.initial_header[1] || !p.initial_header[3] ||
        p.initial_header[2]!=p.layout.cells ||
        p.first_view[0]!=p.layout.first_bias || p.second_view[0]!=p.layout.second_bias ||
        !p.first_view[1] || !p.second_view[1] ||
        uint64_t(p.first_view[0])+p.first_view[1]>p.layout.cells ||
        uint64_t(p.second_view[0])+p.second_view[1]>p.layout.cells ||
        !e.producers[0] || !e.producers[1] || !e.resolve ||
        e.producers[0]==e.producers[1] || e.producers[0]==e.resolve ||
        e.producers[1]==e.resolve || (p.layout.cells+63)/64>e.compute_group_limit_x ||
        e.output.memory_offset!=p.layout.start)
        return false;
    for (unsigned i=0;i<buffers.size();i++) {
        if (!re9_visibility_buffer_ok(buffers[i],sizes[i],e.storage_alignment) ||
            (buffers[i].offset&3))
            return false;
        for (unsigned j=0;j<i;j++) {
            const auto &a=buffers[i], &b=buffers[j];
            if (a.allocation==b.allocation &&
                a.memory_offset<b.memory_offset+sizes[j] &&
                b.memory_offset<a.memory_offset+sizes[i])
                return false;
        }
    }
    return true;
}

static inline bool re9_visibility_write_sets(const Re9VisibilityVulkan &vk,VkDevice device,
                                             const Re9VisibilityEpoch &e)
{
    if (!device || !vk.update || !re9_visibility_epoch_ok(e)) return false;
    const VkDescriptorBufferInfo scratch={e.scratch.buffer,e.scratch.offset,e.plan.bytes};
    const VkDescriptorBufferInfo output={e.output.buffer,e.output.offset,e.plan.layout.cells*8};
    const VkDescriptorBufferInfo views[]={{e.view[0].buffer,e.view[0].offset,8},
                                          {e.view[1].buffer,e.view[1].offset,8}};
    const std::array<VkDescriptorSet,3> sets={e.producers[0],e.producers[1],e.resolve};
    std::array<VkWriteDescriptorSet,6> writes{};
    for (unsigned i=0;i<sets.size();i++) {
        for (unsigned j=0;j<2;j++) {
            auto &w=writes[2*i+j];
            w.sType=VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET;
            w.dstSet=sets[i];
            w.dstBinding=j ? (i==2 ? 1 : 2) : 0;
            w.descriptorCount=1;
            w.descriptorType=VK_DESCRIPTOR_TYPE_STORAGE_BUFFER;
            w.pBufferInfo=j ? (i==2 ? &output : &views[i]) : &scratch;
        }
    }
    vk.update(device,uint32_t(writes.size()),writes.data(),0,nullptr);
    return true;
}

static inline VkBufferMemoryBarrier2 re9_visibility_barrier(Re9VisibilityBuffer b,
    VkDeviceSize size,VkPipelineStageFlags2 from,VkAccessFlags2 from_access,
    VkPipelineStageFlags2 to,VkAccessFlags2 to_access)
{
    VkBufferMemoryBarrier2 out{};
    out.sType=VK_STRUCTURE_TYPE_BUFFER_MEMORY_BARRIER_2;
    out.srcStageMask=from;
    out.srcAccessMask=from_access;
    out.dstStageMask=to;
    out.dstAccessMask=to_access;
    out.srcQueueFamilyIndex=VK_QUEUE_FAMILY_IGNORED;
    out.dstQueueFamilyIndex=VK_QUEUE_FAMILY_IGNORED;
    out.buffer=b.buffer;
    out.offset=b.offset;
    out.size=size;
    return out;
}

static inline void re9_visibility_emit_barriers(const Re9VisibilityVulkan &vk,
    VkCommandBuffer cb,uint32_t count,const VkBufferMemoryBarrier2 *barriers)
{
    VkDependencyInfo info{};
    info.sType=VK_STRUCTURE_TYPE_DEPENDENCY_INFO;
    info.bufferMemoryBarrierCount=count;
    info.pBufferMemoryBarriers=barriers;
    vk.barrier(cb,&info);
}

// Record outside a render pass on the same queue as all producers/consumers.
// The caller must know the queue ordering and the real output lifetime.
// Neither initialization nor set updates modify the visibility output.
static inline bool re9_visibility_begin(const Re9VisibilityVulkan &vk,VkCommandBuffer cb,
                                       const Re9VisibilityEpoch &e)
{
    if (!cb || !vk.barrier || !vk.upload || !vk.fill || !re9_visibility_epoch_ok(e)) return false;
    constexpr VkPipelineStageFlags2 producers=VK_PIPELINE_STAGE_2_COMPUTE_SHADER_BIT |
                                                VK_PIPELINE_STAGE_2_FRAGMENT_SHADER_BIT;
    const VkBufferMemoryBarrier2 before[]={
        re9_visibility_barrier(e.scratch,e.plan.bytes,VK_PIPELINE_STAGE_2_ALL_COMMANDS_BIT,
            VK_ACCESS_2_MEMORY_READ_BIT|VK_ACCESS_2_MEMORY_WRITE_BIT,
            VK_PIPELINE_STAGE_2_TRANSFER_BIT,VK_ACCESS_2_TRANSFER_WRITE_BIT),
        re9_visibility_barrier(e.view[0],8,VK_PIPELINE_STAGE_2_ALL_COMMANDS_BIT,
            VK_ACCESS_2_MEMORY_READ_BIT|VK_ACCESS_2_MEMORY_WRITE_BIT,
            VK_PIPELINE_STAGE_2_TRANSFER_BIT,VK_ACCESS_2_TRANSFER_WRITE_BIT),
        re9_visibility_barrier(e.view[1],8,VK_PIPELINE_STAGE_2_ALL_COMMANDS_BIT,
            VK_ACCESS_2_MEMORY_READ_BIT|VK_ACCESS_2_MEMORY_WRITE_BIT,
            VK_PIPELINE_STAGE_2_TRANSFER_BIT,VK_ACCESS_2_TRANSFER_WRITE_BIT),
    };
    re9_visibility_emit_barriers(vk,cb,3,before);
    vk.upload(cb,e.scratch.buffer,e.scratch.offset,16,e.plan.initial_header.data());
    vk.fill(cb,e.scratch.buffer,e.scratch.offset+16,e.plan.heads_bytes,UINT32_MAX);
    vk.upload(cb,e.view[0].buffer,e.view[0].offset,8,e.plan.first_view.data());
    vk.upload(cb,e.view[1].buffer,e.view[1].offset,8,e.plan.second_view.data());
    const VkBufferMemoryBarrier2 after[]={
        re9_visibility_barrier(e.scratch,e.plan.bytes,VK_PIPELINE_STAGE_2_TRANSFER_BIT,
            VK_ACCESS_2_TRANSFER_WRITE_BIT,producers,VK_ACCESS_2_SHADER_STORAGE_READ_BIT|
            VK_ACCESS_2_SHADER_STORAGE_WRITE_BIT),
        re9_visibility_barrier(e.view[0],8,VK_PIPELINE_STAGE_2_TRANSFER_BIT,
            VK_ACCESS_2_TRANSFER_WRITE_BIT,producers,VK_ACCESS_2_SHADER_STORAGE_READ_BIT),
        re9_visibility_barrier(e.view[1],8,VK_PIPELINE_STAGE_2_TRANSFER_BIT,
            VK_ACCESS_2_TRANSFER_WRITE_BIT,producers,VK_ACCESS_2_SHADER_STORAGE_READ_BIT),
    };
    re9_visibility_emit_barriers(vk,cb,3,after);
    return true;
}

// The caller binds e.producers[view] as set 3 of each patched producer.
// Resolve once, after ALL writers and before the first reader of the epoch.
// This leaves the resolver bound at the compute bind point.
static inline bool re9_visibility_resolve(const Re9VisibilityVulkan &vk,VkCommandBuffer cb,
    const Re9VisibilityEpoch &e,VkPipeline pipeline,VkPipelineLayout layout)
{
    if (!cb || !pipeline || !layout || !vk.barrier || !vk.bind_pipeline ||
        !vk.bind_sets || !vk.dispatch || !re9_visibility_epoch_ok(e)) return false;
    constexpr VkPipelineStageFlags2 producers=VK_PIPELINE_STAGE_2_COMPUTE_SHADER_BIT |
                                                VK_PIPELINE_STAGE_2_FRAGMENT_SHADER_BIT;
    const auto scratch = re9_visibility_barrier(e.scratch,e.plan.bytes,producers,
        VK_ACCESS_2_SHADER_STORAGE_WRITE_BIT,VK_PIPELINE_STAGE_2_COMPUTE_SHADER_BIT,
        VK_ACCESS_2_SHADER_STORAGE_READ_BIT);
    // The game can initialize or consume the same bytes through a different
    // VkBuffer. An output-buffer-scoped barrier would omit those accesses.
    VkMemoryBarrier2 alias{};
    alias.sType=VK_STRUCTURE_TYPE_MEMORY_BARRIER_2;
    alias.srcStageMask=VK_PIPELINE_STAGE_2_ALL_COMMANDS_BIT;
    alias.srcAccessMask=VK_ACCESS_2_MEMORY_READ_BIT|VK_ACCESS_2_MEMORY_WRITE_BIT;
    alias.dstStageMask=VK_PIPELINE_STAGE_2_COMPUTE_SHADER_BIT;
    alias.dstAccessMask=VK_ACCESS_2_SHADER_STORAGE_READ_BIT|VK_ACCESS_2_SHADER_STORAGE_WRITE_BIT;
    VkDependencyInfo dependency{};
    dependency.sType=VK_STRUCTURE_TYPE_DEPENDENCY_INFO;
    dependency.memoryBarrierCount=1;
    dependency.pMemoryBarriers=&alias;
    dependency.bufferMemoryBarrierCount=1;
    dependency.pBufferMemoryBarriers=&scratch;
    vk.barrier(cb,&dependency);
    vk.bind_pipeline(cb,VK_PIPELINE_BIND_POINT_COMPUTE,pipeline);
    vk.bind_sets(cb,VK_PIPELINE_BIND_POINT_COMPUTE,layout,3,1,&e.resolve,0,nullptr);
    vk.dispatch(cb,uint32_t((e.plan.layout.cells+63)/64),1,1);
    alias.srcStageMask=VK_PIPELINE_STAGE_2_COMPUTE_SHADER_BIT;
    alias.srcAccessMask=VK_ACCESS_2_SHADER_STORAGE_WRITE_BIT;
    alias.dstStageMask=VK_PIPELINE_STAGE_2_ALL_COMMANDS_BIT;
    alias.dstAccessMask=VK_ACCESS_2_MEMORY_READ_BIT|VK_ACCESS_2_MEMORY_WRITE_BIT;
    dependency.bufferMemoryBarrierCount=0;
    dependency.pBufferMemoryBarriers=nullptr;
    vk.barrier(cb,&dependency);
    return true;
}

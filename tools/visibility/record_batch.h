#pragma once

#include <span>

#include "record_vulkan.h"

// Allocation identities must include the binding lifetime, even when Vulkan
// reuses a handle or a GPU address. Ranges are in allocation coordinates.
enum class Re9VisibilityOp { initialize, append_compute, append_fragment, consume, other };

struct Re9VisibilityCommand {
    Re9VisibilityOp op;
    std::span<const Re9VisibilityBuffer> accesses;
    void (*record)(VkCommandBuffer, const void *);
    const void *data;
    void (*bind_original_state)(VkCommandBuffer, const void *);
    VkPipelineLayout producer_layout;
    uint32_t view;
    uint32_t max_contributions;
    // A safe insertion boundary outside render passes/dynamic rendering.
    bool outside_rendering;
};

// The adapter must supply a complete, ordered command segment for one queue,
// including every relevant read/write and any indirect or BDA alias. In
// particular, append commands must use the validated rewritten shader ABI,
// and callbacks must replay the original state needed by their commands.
// Initialization describes a proven complete initialization of the union.
// Every range is a live, resolved binding with known extent.
static inline bool re9_visibility_batch(const Re9VisibilityVulkan &vk, VkCommandBuffer cb,
    const Re9VisibilityEpoch &epoch, VkPipeline resolver, VkPipelineLayout resolver_layout,
    std::span<const Re9VisibilityCommand> commands)
{
    if (!cb || !resolver || !resolver_layout || !vk.barrier || !vk.upload ||
        !vk.fill || !vk.bind_pipeline || !vk.bind_sets || !vk.dispatch ||
        !re9_visibility_epoch_ok(epoch) || commands.empty() ||
        commands.front().op != Re9VisibilityOp::initialize ||
        !commands.front().outside_rendering)
        return false;

    const auto &output = epoch.output;
    const VkDeviceSize bytes = epoch.plan.layout.cells * 8;
    size_t resolve_at = commands.size();
    bool compute = false, fragment = false;
    uint32_t remaining = epoch.plan.initial_header[3];
    for (size_t i = 0; i < commands.size(); ++i) {
        const auto &cmd = commands[i];
        if (!cmd.record)
            return false;
        unsigned overlaps = 0;
        const Re9VisibilityBuffer *bound = nullptr;
        for (const auto &range : cmd.accesses) {
            if (!re9_visibility_buffer_ok(range, range.bytes, 1))
                return false;
            if (range.allocation == output.allocation &&
                range.memory_offset < output.memory_offset + bytes &&
                output.memory_offset < range.memory_offset + range.bytes) {
                ++overlaps;
                bound = &range;
            }
            // Dedicated scratch and view allocations are reserved for this epoch.
            if (range.allocation == epoch.scratch.allocation ||
                range.allocation == epoch.view[0].allocation ||
                range.allocation == epoch.view[1].allocation)
                return false;
        }

        switch (cmd.op) {
        case Re9VisibilityOp::initialize:
            if (i || overlaps != 1 || bound->memory_offset != output.memory_offset ||
                bound->bytes != bytes)
                return false;
            break;
        case Re9VisibilityOp::append_compute:
        case Re9VisibilityOp::append_fragment: {
            if (resolve_at != commands.size() || overlaps != 1 ||
                !cmd.bind_original_state || !cmd.producer_layout || cmd.view >= 2 ||
                !cmd.max_contributions || cmd.max_contributions > remaining)
                return false;
            const auto &view = cmd.view ? epoch.plan.second_view : epoch.plan.first_view;
            if (bound->memory_offset != output.memory_offset + uint64_t(view[0]) * 8 ||
                bound->bytes != uint64_t(view[1]) * 8)
                return false;
            remaining -= cmd.max_contributions;
            compute |= cmd.op == Re9VisibilityOp::append_compute;
            fragment |= cmd.op == Re9VisibilityOp::append_fragment;
            break;
        }
        case Re9VisibilityOp::consume:
            if (!cmd.bind_original_state || overlaps != 1 || bound->memory_offset < output.memory_offset ||
                bound->memory_offset + bound->bytes > output.memory_offset + bytes ||
                ((bound->memory_offset - output.memory_offset) | bound->bytes) & 7)
                return false;
            if (resolve_at == commands.size()) {
                if (!compute || !fragment || !cmd.outside_rendering)
                    return false;
                resolve_at = i;
            }
            break;
        case Re9VisibilityOp::other:
            if (overlaps)
                return false;
            break;
        }
    }
    if (resolve_at == commands.size())
        return false;

    // Commit only after validating the entire segment. Callbacks are infallible
    // record-only operations and may not change the approved resource bindings.
    commands.front().record(cb, commands.front().data);
    re9_visibility_begin(vk, cb, epoch);
    for (size_t i = 1; i < commands.size(); ++i) {
        const auto &cmd = commands[i];
        if (i == resolve_at)
            re9_visibility_resolve(vk, cb, epoch, resolver, resolver_layout);
        if (cmd.bind_original_state)
            cmd.bind_original_state(cb, cmd.data);
        if (cmd.op == Re9VisibilityOp::append_compute ||
            cmd.op == Re9VisibilityOp::append_fragment) {
            const auto point = cmd.op == Re9VisibilityOp::append_compute
                ? VK_PIPELINE_BIND_POINT_COMPUTE : VK_PIPELINE_BIND_POINT_GRAPHICS;
            vk.bind_sets(cb, point, cmd.producer_layout, 3, 1, &epoch.producers[cmd.view], 0, nullptr);
        }
        cmd.record(cb, cmd.data);
    }
    return true;
}

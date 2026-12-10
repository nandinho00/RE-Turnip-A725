#include <cassert>
#include <string>

#include "../../tools/visibility/record_batch.h"

static std::string trace;

template <typename Handle> static Handle handle(uintptr_t value)
{
    return reinterpret_cast<Handle>(value);
}

static VKAPI_ATTR void VKAPI_CALL barrier(VkCommandBuffer, const VkDependencyInfo *info)
{
    if (!info->memoryBarrierCount) {
        trace += 'B';
        return;
    }
    const auto &alias = *info->pMemoryBarriers;
    if (info->bufferMemoryBarrierCount) {
        assert(info->pBufferMemoryBarriers->srcStageMask & VK_PIPELINE_STAGE_2_FRAGMENT_SHADER_BIT);
        assert(alias.srcAccessMask & VK_ACCESS_2_MEMORY_WRITE_BIT);
        trace += '<';
    } else {
        assert(alias.dstAccessMask & VK_ACCESS_2_MEMORY_READ_BIT);
        trace += '>';
    }
}

static VKAPI_ATTR void VKAPI_CALL upload(VkCommandBuffer, VkBuffer, VkDeviceSize,
                                       VkDeviceSize, const void *) { trace += 'U'; }
static VKAPI_ATTR void VKAPI_CALL fill(VkCommandBuffer, VkBuffer, VkDeviceSize,
                                     VkDeviceSize, uint32_t value)
{
    assert(value == UINT32_MAX);
    trace += 'F';
}
static VKAPI_ATTR void VKAPI_CALL pipeline(VkCommandBuffer, VkPipelineBindPoint, VkPipeline)
{
    trace += 'P';
}
static VKAPI_ATTR void VKAPI_CALL bind(VkCommandBuffer, VkPipelineBindPoint point,
    VkPipelineLayout, uint32_t set, uint32_t count, const VkDescriptorSet *sets,
    uint32_t, const uint32_t *)
{
    assert(set == 3 && count == 1);
    const auto id = reinterpret_cast<uintptr_t>(*sets);
    assert(point == (id == 2 ? VK_PIPELINE_BIND_POINT_GRAPHICS : VK_PIPELINE_BIND_POINT_COMPUTE));
    trace += char('0' + id);
}
static VKAPI_ATTR void VKAPI_CALL dispatch(VkCommandBuffer, uint32_t x, uint32_t y, uint32_t z)
{
    assert(x == 14528 && y == 1 && z == 1);
    trace += 'D';
}
static void record(VkCommandBuffer, const void *data) { trace += *static_cast<const char *>(data); }
static void state(VkCommandBuffer, const void *) { trace += 'S'; }

int main()
{
    constexpr VkDeviceSize extent = 7372800;
    const Re9VisibilityBuffer first{handle<VkBuffer>(1), 524288, extent, 10, 524288};
    const Re9VisibilityBuffer second{handle<VkBuffer>(1), 589824, extent, 10, 589824};
    const Re9VisibilityBuffer consumer{handle<VkBuffer>(2), 0, extent, 10, 589824};
    const Re9VisibilityBuffer cube{handle<VkBuffer>(3), 0, 2095104, 10, 0};
    Re9VisibilityEpoch epoch{};
    assert(re9_visibility_scratch({10, 524288, extent}, {10, 589824, extent},
                                   4096, 1ull << 27, epoch.plan));
    epoch.output = {handle<VkBuffer>(1), 524288, extent + 65536, 10, 524288};
    epoch.scratch = {handle<VkBuffer>(4), 0, epoch.plan.bytes, 11, 0};
    epoch.view = {{{handle<VkBuffer>(5), 0, 8, 12, 0}, {handle<VkBuffer>(6), 0, 8, 13, 0}}};
    epoch.producers = {handle<VkDescriptorSet>(1), handle<VkDescriptorSet>(2)};
    epoch.resolve = handle<VkDescriptorSet>(3);
    epoch.storage_alignment = 16;
    epoch.compute_group_limit_x = 65535;

    const auto layout = handle<VkPipelineLayout>(1);
    const Re9VisibilityVulkan vk{nullptr, barrier, upload, fill, pipeline, bind, dispatch};
    using Op = Re9VisibilityOp;
    const std::array<Re9VisibilityCommand, 4> good{{
        {Op::initialize, {&epoch.output, 1}, record, "I", nullptr, {}, 0, 0, true},
        {Op::append_compute, {&first, 1}, record, "C", state, layout, 0, 2048, true},
        {Op::append_fragment, {&second, 1}, record, "F", state, layout, 1, 2048, false},
        {Op::consume, {&consumer, 1}, record, "R", state, {}, 0, 0, true},
    }};
    auto replay = [&](const auto &batch) {
        return re9_visibility_batch(vk, handle<VkCommandBuffer>(1), epoch,
                                    handle<VkPipeline>(1), layout, batch);
    };
    assert(replay(good));
    assert(trace == "IBUFUUBS1CS2F<P3D>SR");
    trace.clear();

    auto bad = good;
    bad[2] = {Op::other, {&cube, 1}, record, "X", nullptr, {}, 0, 0, true};
    assert(!replay(bad) && trace.empty());
    bad = good;
    bad[3].outside_rendering = false;
    assert(!replay(bad) && trace.empty());
    bad = good;
    bad[2].max_contributions++;
    assert(!replay(bad) && trace.empty());
    bad = good;
    auto reused = consumer;
    reused.allocation++;
    bad[3].accesses = {&reused, 1};
    assert(!replay(bad) && trace.empty());

    const Re9VisibilityCommand unrelated{Op::other, {&reused, 1}, record, "X", nullptr, {}, 0, 0, true};
    assert(!replay(std::array{good[0], good[1], unrelated, good[3]}) && trace.empty());
}

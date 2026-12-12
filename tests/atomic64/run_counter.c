#include <inttypes.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <vulkan/vulkan.h>

#ifdef PROBE_WINDOWS_AUTO
#include <wchar.h>
#include <windows.h>
#include "embedded_spirv.h"
#endif

static FILE *probe_output;

#define CHECK(call) do {     VkResult result = (call);     if (result != VK_SUCCESS) {         fprintf(probe_output, "%s failed (%d)\n", #call, result);         exit(EXIT_FAILURE);     } } while (0)

enum { GROUPS = 64, LANES = 64, CANDIDATES = GROUPS * LANES };
enum probe_mode { PROBE_SUM, PROBE_CAS, PROBE_UMAX, PROBE_VISIBILITY };

#ifndef PROBE_WINDOWS_AUTO
static uint32_t *load_shader(const char *filename, size_t *size)
{
    FILE *file = fopen(filename, "rb");
    if (!file || fseek(file, 0, SEEK_END))
        exit(EXIT_FAILURE);
    long length = ftell(file);
    if (length <= 0 || length % 4 || fseek(file, 0, SEEK_SET))
        exit(EXIT_FAILURE);
    *size = (size_t)length;
    uint32_t *code = malloc(*size);
    if (!code || fread(code, 1, *size, file) != *size)
        exit(EXIT_FAILURE);
    fclose(file);
    return code;
}

#endif

static uint64_t umax_candidate(unsigned scenario, unsigned i)
{
    switch (scenario) {
    case 0: // Independent max(low) and max(high) would produce a nonexistent pair.
        return i == CANDIDATES / 2 ? UINT64_C(0x0000000200000000) : UINT64_C(0x00000001ffffffff);
    case 1: // High words tie. Low words include values beyond INT32_MAX.
        return UINT64_C(0x8000000000000000) | (uint32_t)(i * UINT32_C(2246822519));
    case 2: // The initial value already wins, including duplicate maxima.
        return i <= 1 ? UINT64_MAX : (uint64_t)i << 32;
    default: // Unsorted full-width values, plus a maximum well above signed range.
        return i == 19 ? UINT64_C(0xfffffffffffffffe)
                       : i * UINT64_C(0x9e3779b97f4a7c15);
    }
}

static int test_umax(VkDevice device, VkQueue queue, const VkSubmitInfo *submit, uint32_t *words)
{
    const char *names[] = { "crossed halves", "equal high words", "initial maximum", "full range" };
    VkFenceCreateInfo fence_info = { .sType = VK_STRUCTURE_TYPE_FENCE_CREATE_INFO };
    VkFence fence;
    CHECK(vkCreateFence(device, &fence_info, NULL, &fence));
    int status = EXIT_SUCCESS;
    for (unsigned scenario = 0; scenario < sizeof(names) / sizeof(names[0]); ++scenario) {
        unsigned passed = 0;
        uint64_t expected = 0, actual = 0;
        for (unsigned round = 0; round < 32; ++round) {
            words[0] = words[1] = 0;
            expected = 0;
            for (unsigned i = 0; i <= CANDIDATES; ++i) {
                // Rotate contenders across lanes without moving the initial slot.
                unsigned input = i ? 1 + (i - 1 + round * 127) % CANDIDATES : 0;
                uint64_t candidate = umax_candidate(scenario, input);
                words[2 + 2 * i] = (uint32_t)candidate;
                words[3 + 2 * i] = (uint32_t)(candidate >> 32);
                if (candidate > expected)
                    expected = candidate;
            }
            CHECK(vkResetFences(device, 1, &fence));
            CHECK(vkQueueSubmit(queue, 1, submit, fence));
            CHECK(vkWaitForFences(device, 1, &fence, VK_TRUE, UINT64_C(30000000000)));
            const uint32_t winner = words[0];
            if (winner > CANDIDATES || words[1]) {
                fprintf(probe_output, "FAIL UMax %s: invalid index=%" PRIu32 " flags=%" PRIu32 "\n",
                    names[scenario], winner, words[1]);
                status = EXIT_FAILURE;
                break;
            }
            actual = ((uint64_t)words[3 + 2 * winner] << 32) | words[2 + 2 * winner];
            if (actual != expected || (scenario == 2 && winner != 0)) {
                status = EXIT_FAILURE;
                break;
            }
            ++passed;
        }
        fprintf(probe_output, "%s UMax %s: %u/32 rounds, actual=%016" PRIx64 " expected=%016" PRIx64 "\n",
            passed == 32 ? "PASS" : "FAIL", names[scenario], passed, actual, expected);
    }
    vkDestroyFence(device, fence, NULL);
    return status;
}

static int test_visibility(VkQueue queue, const VkSubmitInfo *submit, uint32_t *words)
{
    enum { CELLS = 64, OUTPUT_WORD = 2 + CELLS };
    int result = EXIT_SUCCESS;
    for (unsigned scenario = 0; scenario < 3; ++scenario) {
        const int overflow = scenario == 2;
        const int seeded = scenario != 0;
        words[0] = overflow ? CANDIDATES - 1 : 0;
        words[1] = 0;
        for (unsigned cell = 0; cell < CELLS; ++cell) {
            words[2 + cell] = UINT32_MAX;
            words[OUTPUT_WORD + 2 * cell] = seeded ? 7 : 0;
            words[OUTPUT_WORD + 2 * cell + 1] = seeded && (cell & 1u) ? 3 : 0;
        }

        CHECK(vkQueueSubmit(queue, 1, submit, VK_NULL_HANDLE));
        CHECK(vkQueueWaitIdle(queue));
        int ok = words[1] == (uint32_t)overflow &&
            words[0] == (uint32_t)(overflow ? 2 * CANDIDATES - 1 : CANDIDATES);
        for (unsigned cell = 0; cell < CELLS; ++cell) {
            const int keep_seed = overflow || cell == CELLS - 1 || (seeded && (cell & 1u));
            uint32_t low = keep_seed && seeded ? 7 : 0;
            uint32_t high = keep_seed ? (seeded && (cell & 1u) ? 3 : 0) : 2;
            if (words[OUTPUT_WORD + 2 * cell] != low || words[OUTPUT_WORD + 2 * cell + 1] != high)
                ok = 0;
        }
        const char *names[] = { "cleared output", "existing maxima and untouched cell", "overflow leaves output intact" };
        fprintf(probe_output, "%s visibility: %s\n", ok ? "PASS" : "FAIL", names[scenario]);
        if (!ok)
            result = EXIT_FAILURE;
    }
    return result;
}

static int run_probe(const uint32_t *code, size_t code_size, enum probe_mode mode, int require_turnip,
    const uint32_t *resolve_code, size_t resolve_size)
{
    VkApplicationInfo app = { .sType = VK_STRUCTURE_TYPE_APPLICATION_INFO,
        .apiVersion = VK_API_VERSION_1_3 };
    VkInstanceCreateInfo instance_info = { .sType = VK_STRUCTURE_TYPE_INSTANCE_CREATE_INFO,
        .pApplicationInfo = &app };
    VkInstance instance;
    CHECK(vkCreateInstance(&instance_info, NULL, &instance));

    uint32_t count = 0;
    CHECK(vkEnumeratePhysicalDevices(instance, &count, NULL));
    if (!count) {
        fputs("No Vulkan device\n", probe_output);
        return EXIT_FAILURE;
    }
    VkPhysicalDevice *devices = calloc(count, sizeof(*devices));
    if (!devices)
        return EXIT_FAILURE;
    CHECK(vkEnumeratePhysicalDevices(instance, &count, devices));
    VkPhysicalDevice physical = devices[0];
    free(devices);
    VkPhysicalDeviceDriverProperties driver = {
        .sType = VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_DRIVER_PROPERTIES };
    VkPhysicalDeviceIDProperties ids = {
        .sType = VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_ID_PROPERTIES, .pNext = &driver };
    VkPhysicalDeviceProperties2 props = {
        .sType = VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_PROPERTIES_2, .pNext = &ids };
    vkGetPhysicalDeviceProperties2(physical, &props);
    const VkPhysicalDeviceProperties *properties = &props.properties;
    fprintf(probe_output, "Device: %s vendor=0x%04x device=0x%04x Vulkan=%u.%u.%u driverVersion=0x%08x\n",
        properties->deviceName, properties->vendorID, properties->deviceID,
        VK_API_VERSION_MAJOR(properties->apiVersion), VK_API_VERSION_MINOR(properties->apiVersion),
        VK_API_VERSION_PATCH(properties->apiVersion), properties->driverVersion);
    fprintf(probe_output, "Driver: id=%d name=%s info=%s conformance=%u.%u.%u.%u\n",
        driver.driverID, driver.driverName, driver.driverInfo, driver.conformanceVersion.major,
        driver.conformanceVersion.minor, driver.conformanceVersion.subminor,
        driver.conformanceVersion.patch);
    const uint8_t *uuids[] = { ids.deviceUUID, ids.driverUUID, properties->pipelineCacheUUID };
    const char *uuid_names[] = { "deviceUUID", "driverUUID", "pipelineCacheUUID" };
    for (size_t i = 0; i < 3; ++i) {
        fprintf(probe_output, "%s=", uuid_names[i]);
        for (size_t j = 0; j < VK_UUID_SIZE; ++j)
            fprintf(probe_output, "%02x", uuids[i][j]);
        fputc('\n', probe_output);
    }
    VkPhysicalDeviceShaderAtomicInt64Features atomics = {
        .sType = VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_SHADER_ATOMIC_INT64_FEATURES };
    VkPhysicalDeviceFeatures2 features = {
        .sType = VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_FEATURES_2, .pNext = &atomics };
    vkGetPhysicalDeviceFeatures2(physical, &features);
    fprintf(probe_output, "Reported Vulkan features: shaderInt64=%u shaderBufferInt64Atomics=%u shaderSharedInt64Atomics=%u\n",
        features.features.shaderInt64, atomics.shaderBufferInt64Atomics, atomics.shaderSharedInt64Atomics);
    if (require_turnip && driver.driverID != VK_DRIVER_ID_MESA_TURNIP) {
        fputs("The loader did not report Mesa Turnip. No probe was dispatched.\n", probe_output);
        vkDestroyInstance(instance, NULL);
        return EXIT_FAILURE;
    }

    vkGetPhysicalDeviceQueueFamilyProperties(physical, &count, NULL);
    VkQueueFamilyProperties *families = calloc(count, sizeof(*families));
    if (!families)
        return EXIT_FAILURE;
    vkGetPhysicalDeviceQueueFamilyProperties(physical, &count, families);
    uint32_t family = 0;
    while (family < count && !(families[family].queueFlags & VK_QUEUE_COMPUTE_BIT))
        ++family;
    free(families);
    if (family == count)
        return EXIT_FAILURE;

    float priority = 1;
    VkPhysicalDeviceVulkanMemoryModelFeatures memory_model = {
        .sType = VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_VULKAN_MEMORY_MODEL_FEATURES };
    VkPhysicalDeviceFeatures2 supported = {
        .sType = VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_FEATURES_2, .pNext = &memory_model };
    vkGetPhysicalDeviceFeatures2(physical, &supported);
    if (!memory_model.vulkanMemoryModel) {
        fputs("Vulkan memory model unavailable\n", probe_output);
        return EXIT_FAILURE;
    }
    memory_model.vulkanMemoryModelDeviceScope = VK_FALSE;
    memory_model.vulkanMemoryModelAvailabilityVisibilityChains = VK_FALSE;
    VkDeviceQueueCreateInfo queue_info = { .sType = VK_STRUCTURE_TYPE_DEVICE_QUEUE_CREATE_INFO,
        .queueFamilyIndex = family, .queueCount = 1, .pQueuePriorities = &priority };
    VkDeviceCreateInfo device_info = { .sType = VK_STRUCTURE_TYPE_DEVICE_CREATE_INFO,
        .pNext = &memory_model, .queueCreateInfoCount = 1, .pQueueCreateInfos = &queue_info };
    VkDevice device;
    CHECK(vkCreateDevice(physical, &device_info, NULL, &device));
    VkQueue queue;
    vkGetDeviceQueue(device, family, 0, &queue);

    const VkDeviceSize buffer_size = mode == PROBE_VISIBILITY ? 8 + 64 * 12 + CANDIDATES * 12
        : mode == PROBE_UMAX ? 8 + 8 * (CANDIDATES + 1)
        : mode == PROBE_CAS ? 8 + 16 * CANDIDATES : 8;
    VkBufferCreateInfo buffer_info = { .sType = VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO,
        .size = buffer_size, .usage = VK_BUFFER_USAGE_STORAGE_BUFFER_BIT };
    VkBuffer buffer;
    CHECK(vkCreateBuffer(device, &buffer_info, NULL, &buffer));
    VkMemoryRequirements req;
    VkPhysicalDeviceMemoryProperties memory_props;
    vkGetBufferMemoryRequirements(device, buffer, &req);
    vkGetPhysicalDeviceMemoryProperties(physical, &memory_props);
    const VkMemoryPropertyFlags host_flags = VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT |
        VK_MEMORY_PROPERTY_HOST_COHERENT_BIT;
    uint32_t type = 0;
    while (type < memory_props.memoryTypeCount &&
           (!(req.memoryTypeBits & (1u << type)) ||
            (memory_props.memoryTypes[type].propertyFlags & host_flags) != host_flags))
        ++type;
    if (type == memory_props.memoryTypeCount) {
        fputs("No coherent host-visible memory type for the storage buffer\n", probe_output);
        return EXIT_FAILURE;
    }

    VkMemoryAllocateInfo allocation = { .sType = VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO,
        .allocationSize = req.size, .memoryTypeIndex = type };
    VkDeviceMemory memory;
    CHECK(vkAllocateMemory(device, &allocation, NULL, &memory));
    CHECK(vkBindBufferMemory(device, buffer, memory, 0));
    void *mapped;
    CHECK(vkMapMemory(device, memory, 0, VK_WHOLE_SIZE, 0, &mapped));
    uint32_t *words = mapped;

    VkDescriptorSetLayoutBinding binding = { .binding = 0,
        .descriptorType = VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, .descriptorCount = 1,
        .stageFlags = VK_SHADER_STAGE_COMPUTE_BIT };
    VkDescriptorSetLayoutCreateInfo layout_info = {
        .sType = VK_STRUCTURE_TYPE_DESCRIPTOR_SET_LAYOUT_CREATE_INFO,
        .bindingCount = 1, .pBindings = &binding };
    VkDescriptorSetLayout layout;
    CHECK(vkCreateDescriptorSetLayout(device, &layout_info, NULL, &layout));
    VkDescriptorPoolSize pool_size = { VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, 1 };
    VkDescriptorPoolCreateInfo pool_info = { .sType = VK_STRUCTURE_TYPE_DESCRIPTOR_POOL_CREATE_INFO,
        .maxSets = 1, .poolSizeCount = 1, .pPoolSizes = &pool_size };
    VkDescriptorPool pool;
    CHECK(vkCreateDescriptorPool(device, &pool_info, NULL, &pool));
    VkDescriptorSetAllocateInfo set_info = { .sType = VK_STRUCTURE_TYPE_DESCRIPTOR_SET_ALLOCATE_INFO,
        .descriptorPool = pool, .descriptorSetCount = 1, .pSetLayouts = &layout };
    VkDescriptorSet set;
    CHECK(vkAllocateDescriptorSets(device, &set_info, &set));
    VkDescriptorBufferInfo descriptor = { .buffer = buffer, .range = buffer_size };
    VkWriteDescriptorSet write = { .sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET,
        .dstSet = set, .descriptorCount = 1, .descriptorType = VK_DESCRIPTOR_TYPE_STORAGE_BUFFER,
        .pBufferInfo = &descriptor };
    vkUpdateDescriptorSets(device, 1, &write, 0, NULL);

    VkPipelineLayoutCreateInfo pipeline_layout_info = {
        .sType = VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO,
        .setLayoutCount = 1, .pSetLayouts = &layout };
    VkPipelineLayout pipeline_layout;
    CHECK(vkCreatePipelineLayout(device, &pipeline_layout_info, NULL, &pipeline_layout));
    VkShaderModuleCreateInfo shader_info = { .sType = VK_STRUCTURE_TYPE_SHADER_MODULE_CREATE_INFO,
        .codeSize = code_size, .pCode = code };
    VkShaderModule shader;
    CHECK(vkCreateShaderModule(device, &shader_info, NULL, &shader));
    VkComputePipelineCreateInfo pipeline_info = {
        .sType = VK_STRUCTURE_TYPE_COMPUTE_PIPELINE_CREATE_INFO,
        .stage = { .sType = VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO,
            .stage = VK_SHADER_STAGE_COMPUTE_BIT, .module = shader, .pName = "main" },
        .layout = pipeline_layout };
    VkPipeline pipeline;
    CHECK(vkCreateComputePipelines(device, VK_NULL_HANDLE, 1, &pipeline_info, NULL, &pipeline));
    VkPipeline resolve_pipeline = VK_NULL_HANDLE;
    if (mode == PROBE_VISIBILITY) {
        shader_info.codeSize = resolve_size;
        shader_info.pCode = resolve_code;
        VkShaderModule resolve_shader;
        CHECK(vkCreateShaderModule(device, &shader_info, NULL, &resolve_shader));
        pipeline_info.stage.module = resolve_shader;
        CHECK(vkCreateComputePipelines(device, VK_NULL_HANDLE, 1, &pipeline_info, NULL, &resolve_pipeline));
        vkDestroyShaderModule(device, resolve_shader, NULL);
    }


    VkCommandPoolCreateInfo commands_info = { .sType = VK_STRUCTURE_TYPE_COMMAND_POOL_CREATE_INFO,
        .queueFamilyIndex = family };
    VkCommandPool commands;
    CHECK(vkCreateCommandPool(device, &commands_info, NULL, &commands));
    VkCommandBufferAllocateInfo cmd_info = { .sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO,
        .commandPool = commands, .level = VK_COMMAND_BUFFER_LEVEL_PRIMARY, .commandBufferCount = 1 };
    VkCommandBuffer cmd;
    CHECK(vkAllocateCommandBuffers(device, &cmd_info, &cmd));
    VkCommandBufferBeginInfo begin = { .sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO };
    CHECK(vkBeginCommandBuffer(cmd, &begin));
    vkCmdBindPipeline(cmd, VK_PIPELINE_BIND_POINT_COMPUTE, pipeline);
    vkCmdBindDescriptorSets(cmd, VK_PIPELINE_BIND_POINT_COMPUTE, pipeline_layout, 0, 1, &set, 0, NULL);
    vkCmdDispatch(cmd, GROUPS, 1, 1);
    if (resolve_pipeline) {
        VkMemoryBarrier producer_writes = { .sType = VK_STRUCTURE_TYPE_MEMORY_BARRIER,
            .srcAccessMask = VK_ACCESS_SHADER_WRITE_BIT, .dstAccessMask = VK_ACCESS_SHADER_READ_BIT };
        vkCmdPipelineBarrier(cmd, VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT,
            VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT, 0, 1, &producer_writes, 0, NULL, 0, NULL);
        vkCmdBindPipeline(cmd, VK_PIPELINE_BIND_POINT_COMPUTE, resolve_pipeline);
        vkCmdDispatch(cmd, 1, 1, 1);
    }

    VkMemoryBarrier barrier = { .sType = VK_STRUCTURE_TYPE_MEMORY_BARRIER,
        .srcAccessMask = VK_ACCESS_SHADER_WRITE_BIT, .dstAccessMask = VK_ACCESS_HOST_READ_BIT };
    vkCmdPipelineBarrier(cmd, VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT,
        VK_PIPELINE_STAGE_HOST_BIT, 0, 1, &barrier, 0, NULL, 0, NULL);
    CHECK(vkEndCommandBuffer(cmd));
    VkSubmitInfo submit = { .sType = VK_STRUCTURE_TYPE_SUBMIT_INFO,
        .commandBufferCount = 1, .pCommandBuffers = &cmd };

    const uint64_t seeds[] = { 0, UINT64_C(0x01234567fffffff8), UINT64_MAX - 2 };
    uint64_t total = 0;
    for (uint32_t i = 0; i < GROUPS * LANES; ++i)
        total += ((uint64_t)(i & 3u) << 32) | (0xfffffff0u + (i & 15u));

    int status = mode == PROBE_UMAX ? test_umax(device, queue, &submit, words)
        : mode == PROBE_VISIBILITY ? test_visibility(queue, &submit, words) : EXIT_SUCCESS;
    for (size_t i = 0; mode == PROBE_SUM && i < sizeof(seeds) / sizeof(seeds[0]); ++i) {
        words[0] = (uint32_t)seeds[i];
        words[1] = (uint32_t)(seeds[i] >> 32);
        CHECK(vkQueueSubmit(queue, 1, &submit, VK_NULL_HANDLE));
        CHECK(vkQueueWaitIdle(queue));
        uint64_t actual = ((uint64_t)words[1] << 32) | words[0];
        uint64_t expected = seeds[i] + total;
        fprintf(probe_output, "%s seed=%016" PRIx64 " actual=%016" PRIx64 " expected=%016" PRIx64 "\n",
            actual == expected ? "PASS" : "FAIL", seeds[i], actual, expected);
        if (actual != expected)
            status = EXIT_FAILURE;
    }

    for (unsigned round = 0; mode == PROBE_CAS && round < 32; ++round) {
        memset(words, 0xff, (size_t)buffer_size);
        words[0] = words[1] = 0;
        CHECK(vkQueueSubmit(queue, 1, &submit, VK_NULL_HANDLE));
        CHECK(vkQueueWaitIdle(queue));
        const uint32_t winner = words[0];
        unsigned initial_returns = 0;
        unsigned errors = winner == 0 || winner > GROUPS * LANES || words[1] != 0;
        for (unsigned i = 0; i < GROUPS * LANES; ++i) {
            const uint32_t *old = &words[2 + 4 * i];
            const uint32_t key = old[1] ^ UINT32_C(0xcafebabe);
            initial_returns += key == 0;
            if (key != (i + 1 == winner ? 0 : winner) ||
                old[0] != UINT32_C(0x5a5aa5a5) ||
                old[2] != UINT32_C(0x5a5aa5a5) ||
                old[3] != UINT32_C(0xcafebabe))
                ++errors;
        }
        if (errors || initial_returns != 1) {
            fprintf(probe_output, "FAIL indexed CAS round=%u winner=%u initial_returns=%u errors=%u\n",
                round, winner, initial_returns, errors);
            status = EXIT_FAILURE;
            break;
        }
    }
    if (mode == PROBE_CAS && status == EXIT_SUCCESS)
        fprintf(probe_output, "PASS indexed CAS: 32 rounds, %u competing invocations per round\n", GROUPS * LANES);

    vkDestroyCommandPool(device, commands, NULL);
    vkDestroyPipeline(device, resolve_pipeline, NULL);
    vkDestroyPipeline(device, pipeline, NULL);
    vkDestroyShaderModule(device, shader, NULL);
    vkDestroyPipelineLayout(device, pipeline_layout, NULL);
    vkDestroyDescriptorPool(device, pool, NULL);
    vkDestroyDescriptorSetLayout(device, layout, NULL);
    vkUnmapMemory(device, memory);
    vkDestroyBuffer(device, buffer, NULL);
    vkFreeMemory(device, memory, NULL);
    vkDestroyDevice(device, NULL);
    vkDestroyInstance(instance, NULL);
    return status;
}

#ifdef PROBE_WINDOWS_AUTO
int WINAPI WinMain(HINSTANCE instance, HINSTANCE previous, LPSTR command_line, int show)
{
    (void)instance;
    (void)previous;
    (void)command_line;
    (void)show;
    static wchar_t path[32768];
#ifdef PROBE03
    const wchar_t filename[] = L"probe-umax.txt";
    const wchar_t title[] = L"Turnip Probe03";
#else
    const wchar_t filename[] = L"probe-exp10.txt";
    const wchar_t title[] = L"Turnip Probe02";
#endif
    const DWORD capacity = sizeof(path) / sizeof(path[0]);
    const DWORD length = GetModuleFileNameW(NULL, path, capacity);
    wchar_t *separator = length && length < capacity ? wcsrchr(path, L'\\') : NULL;
    if (!separator || (size_t)(separator + 1 - path) + sizeof(filename) / sizeof(filename[0]) > capacity) {
        MessageBoxW(NULL, L"Could not locate the probe folder.", title, MB_ICONERROR);
        return EXIT_FAILURE;
    }
    memcpy(separator + 1, filename, sizeof(filename));
    probe_output = _wfopen(path, L"w");
    if (!probe_output) {
        MessageBoxW(NULL, L"Could not write probe-exp10.txt beside the executable.",
            title, MB_ICONERROR);
        return EXIT_FAILURE;
    }
    setvbuf(probe_output, NULL, _IONBF, 0);

#ifdef PROBE03
    fputs("=== Indexed 64-bit UMax ===\n", probe_output);
    const int passed = run_probe(indexed_umax, sizeof(indexed_umax), PROBE_UMAX, 1, NULL, 0) == EXIT_SUCCESS;
#else
    fputs("=== Indexed CAS ===\n", probe_output);
    const int cas_result = run_probe(indexed_cas, sizeof(indexed_cas), PROBE_CAS, 1, NULL, 0);
    fputs("=== Split sum ===\n", probe_output);
    const int sum_result = run_probe(split_counter, sizeof(split_counter), PROBE_SUM, 1, NULL, 0);
    const int passed = cas_result == EXIT_SUCCESS && sum_result == EXIT_SUCCESS;
#endif
    fprintf(probe_output, "Overall: %s\n", passed ? "PASS" : "FAIL");
    fclose(probe_output);
    MessageBoxW(NULL, passed ? L"The probe passed. Open the result beside the executable."
        : L"The probe did not pass. Open the result beside the executable.", title,
        passed ? MB_ICONINFORMATION : MB_ICONWARNING);
    return passed ? EXIT_SUCCESS : EXIT_FAILURE;
}
#else
int main(int argc, char **argv)
{
    probe_output = stdout;
    const int require_turnip = argc > 1 && strcmp(argv[1], "--require-turnip") == 0;
    const char *program = argv[0];
    argc -= require_turnip;
    argv += require_turnip;
    const enum probe_mode mode = argc == 4 && strcmp(argv[2], "visibility") == 0 ? PROBE_VISIBILITY
        : argc == 3 && strcmp(argv[2], "umax") == 0 ? PROBE_UMAX
        : argc == 3 && strcmp(argv[2], "cas") == 0 ? PROBE_CAS : PROBE_SUM;
    if (argc != 2 && mode == PROBE_SUM) {
        fprintf(probe_output, "usage: %s [--require-turnip] shader.spv [cas|umax|visibility resolve.spv]\n", program);
        return EXIT_FAILURE;
    }
    size_t code_size;
    uint32_t *code = load_shader(argv[1], &code_size);
    size_t resolve_size = 0;
    uint32_t *resolve = mode == PROBE_VISIBILITY ? load_shader(argv[3], &resolve_size) : NULL;
    int result = run_probe(code, code_size, mode, require_turnip, resolve, resolve_size);
    free(resolve);
    free(code);
    return result;
}
#endif

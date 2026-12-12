#define _GNU_SOURCE
#define VKD3D_DBG_CHANNEL VKD3D_DBG_CHANNEL_SHADER
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "vkd3d_shader.h"

int main(int argc, char **argv)
{
    const bool pixel = argc == 4 && strcmp(argv[3], "pixel") == 0;
    if (argc != 3 && !pixel) {
        fprintf(stderr, "usage: %s input.dxil output.spv [pixel]\n", argv[0]);
        return EXIT_FAILURE;
    }
    FILE *input = fopen(argv[1], "rb");
    if (!input || fseek(input, 0, SEEK_END))
        return EXIT_FAILURE;
    long length = ftell(input);
    if (length <= 0 || fseek(input, 0, SEEK_SET))
        return EXIT_FAILURE;
    void *data = malloc((size_t)length);
    if (!data || fread(data, 1, (size_t)length, input) != (size_t)length)
        return EXIT_FAILURE;
    fclose(input);

    const struct vkd3d_shader_code dxil = { .code = data, .size = (size_t)length };
    struct vkd3d_shader_code spirv = { 0 };
    const struct vkd3d_shader_resource_binding uav = {
        .type = VKD3D_SHADER_DESCRIPTOR_TYPE_UAV, .register_count = 1,
        .shader_visibility = pixel ? VKD3D_SHADER_VISIBILITY_PIXEL : VKD3D_SHADER_VISIBILITY_COMPUTE,
        .flags = VKD3D_SHADER_BINDING_FLAG_BUFFER | VKD3D_SHADER_BINDING_FLAG_RAW_SSBO,
    };
    const struct vkd3d_shader_interface_info interface_info = {
        .min_ssbo_alignment = 4, .bindings = &uav, .binding_count = 1,
        .stage = pixel ? VK_SHADER_STAGE_FRAGMENT_BIT : VK_SHADER_STAGE_COMPUTE_BIT,
    };
    const struct vkd3d_shader_compile_arguments args = {
        .target = VKD3D_SHADER_TARGET_SPIRV_VULKAN_1_0,
        .min_subgroup_size = 32, .max_subgroup_size = 128,
        .nv_shader_extn_uav_slot = UINT32_MAX, .nv_shader_extn_uav_space = UINT32_MAX,
    };
    int result = vkd3d_shader_compile_dxbc(&dxil, &spirv, NULL, 0, &interface_info, &args);
    free(data);
    if (result < 0) {
        fprintf(stderr, "VKD3D shader translation failed (%d)\n", result);
        return EXIT_FAILURE;
    }

    FILE *output = fopen(argv[2], "wb");
    if (!output) {
        vkd3d_shader_free_shader_code(&spirv);
        return EXIT_FAILURE;
    }
    size_t written = fwrite(spirv.code, 1, spirv.size, output);
    int close_status = fclose(output);
    int status = written == spirv.size && !close_status ? EXIT_SUCCESS : EXIT_FAILURE;
    vkd3d_shader_free_shader_code(&spirv);
    return status;
}

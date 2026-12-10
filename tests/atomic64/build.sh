#!/usr/bin/env bash
set -euo pipefail

if (( $# < 3 || $# > 4 )) || [[ ${4:-umax} != umax && ${4:-umax} != visibility ]]; then
    echo "Usage: $0 VKD3D_SOURCE VKD3D_NATIVE_BUILD OUTPUT_DIR [umax|visibility]" >&2
    exit 2
fi

source_dir=$(realpath "$1")
vkd_build=$(realpath "$2")
mkdir -p "$3"
output_dir=$(realpath "$3")
probe_dir=$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)

"${CC:-cc}" -std=c11 -Wall -Wextra -Werror -c \
    -I"$source_dir/include" -I"$source_dir/include/private" \
    -I"$source_dir/khronos/Vulkan-Headers/include" \
    -I"$vkd_build/libs/vkd3d-common/libvkd3d_common.a.p" \
    "$probe_dir/translate_dxil.c" -o "$output_dir/translate-dxil.o"
"${CXX:-c++}" "$output_dir/translate-dxil.o" -Wl,--start-group \
    "$vkd_build/libs/vkd3d-shader/libvkd3d-shader.a" \
    "$vkd_build/libs/vkd3d-common/libvkd3d_common.a" \
    "$vkd_build/subprojects/dxil-spirv/libdxil-spirv.a" \
    "$vkd_build/subprojects/dxil-spirv/libdxbc_spv_module.a" \
    "$vkd_build/subprojects/dxil-spirv/subprojects/dxbc-spirv/libdxbc_spv.a" \
    -Wl,--end-group -pthread -ldl -o "$output_dir/translate-dxil"
shaders=(split-counter indexed-cas)
case "${4:-}" in
    umax) shaders=(indexed-umax) ;;
    visibility) shaders=(visibility-producer visibility-resolve visibility-pixel) ;;
esac
for shader in "${shaders[@]}"; do
    profile=cs_6_0
    source="$probe_dir/${shader//-/_}.hlsl"
    defines=()
    translate_args=()
    case "$shader" in
        visibility-producer) source="$probe_dir/visibility_umax.hlsl" ;;
        visibility-resolve)
            source="$probe_dir/visibility_umax.hlsl"
            defines=(-D VISIBILITY_RESOLVE)
            ;;
        visibility-pixel)
            source="$probe_dir/visibility_umax.hlsl"
            profile=ps_6_0
            defines=(-D VISIBILITY_PIXEL)
            translate_args=(pixel)
            ;;
    esac
    "${DXC:-dxc}" -T "$profile" -E main "${defines[@]}" "$source" -Fo "$output_dir/$shader.dxil"
    "$output_dir/translate-dxil" "$output_dir/$shader.dxil" "$output_dir/$shader-vkd3d.spv" "${translate_args[@]}"
    spirv-val --target-env vulkan1.3 "$output_dir/$shader-vkd3d.spv"
    spirv-dis "$output_dir/$shader-vkd3d.spv" -o "$output_dir/$shader-vkd3d.spvasm"
    if grep -Eq 'OpCapability +Int64(Atomics)?$' "$output_dir/$shader-vkd3d.spvasm"; then
        echo "$shader unexpectedly requires 64-bit shader support." >&2
        exit 1
    fi
done
"${CC:-cc}" -std=c11 -Wall -Wextra -Werror \
    -I"$source_dir/khronos/Vulkan-Headers/include" \
    "$probe_dir/run_counter.c" -l:libvulkan.so.1 -o "$output_dir/run-counter"

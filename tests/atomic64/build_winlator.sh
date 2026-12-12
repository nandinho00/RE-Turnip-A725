#!/usr/bin/env bash
set -euo pipefail

if (( $# < 3 || $# > 4 )) || [[ ${4:-umax} != umax ]]; then
    echo "Usage: $0 VULKAN_HEADERS_INCLUDE SPIRV_DIR OUTPUT_DIR [umax]" >&2
    exit 2
fi

headers=$(realpath "$1")
spirv=$(realpath "$2")
mkdir -p "$3"
output=$(realpath "$3")
probe_dir=$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)

shaders=(indexed-cas split-counter)
defines=(-DPROBE_WINDOWS_AUTO)
if (( $# == 4 )); then
    shaders=(indexed-umax)
    defines+=(-DPROBE03)
fi
python3 - "$spirv" "$output/embedded_spirv.h" "${shaders[@]}" <<'PY_EMBED'
from pathlib import Path
import struct
import sys

source, output = map(Path, sys.argv[1:3])
with output.open("w") as header:
    for name in sys.argv[3:]:
        binary = (source / f"{name}-vkd3d.spv").read_bytes()
        words = [word for (word,) in struct.iter_unpack("<I", binary)]
        if not words or words[0] != 0x07230203:
            raise SystemExit(f"{name}: invalid SPIR-V magic")
        header.write(f"static const uint32_t {name.replace('-', '_')}[] = {{\n")
        for i in range(0, len(words), 8):
            header.write("    " + ", ".join(f"0x{word:08x}u" for word in words[i:i+8]) + ",\n")
        header.write("};\n")
PY_EMBED

x86_64-w64-mingw32-clang -std=c11 -Wall -Wextra -Werror "${defines[@]}" -I"$headers" -I"$output" \
    -c "$probe_dir/run_counter.c" -o "$output/run-probe.o"

# Link against the Wine-supplied Vulkan loader, keeping the same loader
# selection and driver diagnostics as the native probe.
{
    printf 'LIBRARY vulkan-1.dll\nEXPORTS\n'
    llvm-nm --undefined-only "$output/run-probe.o" |
        awk '$NF ~ /^(__imp_)?vk[A-Z]/ { sub(/^__imp_/, "", $NF); print $NF }'
} > "$output/vulkan-1.def"
llvm-dlltool -m i386:x86-64 -d "$output/vulkan-1.def" -l "$output/libvulkan-1.a"
x86_64-w64-mingw32-clang "$output/run-probe.o" -L"$output" -lvulkan-1 -mwindows \
    -o "$output/run-probe-winlator-x64.exe"

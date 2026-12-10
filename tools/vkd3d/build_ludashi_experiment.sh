#!/usr/bin/env bash
set -euo pipefail
root=$(cd "$(dirname "$0")/../.." && pwd)
qsa=$(realpath "$1")
toolchain=${2:-/tmp/a725-llvm-mingw}
stage="$root/turnip_workdir/vkd3d-ludashi-base"
patch="$root/patches/vkd3d/0003-re9-fd725-experimental-options11.patch"
source "$root/turnip_workdir/cloud-tools/activate.sh"
export PATH="$toolchain/bin:$PATH"
VKD3D_BUILD_ARCHES=win64 bash "$root/tools/vkd3d/build_ludashi_base.sh" /workspace/vkd3d-proton "$toolchain" "$stage"
git -C "$stage/source" apply --check "$patch"
git -C "$stage/source" apply "$patch"
trap 'git -C "$stage/source" apply --reverse "$patch"' EXIT
ninja -C "$stage/win64" -j "${VKD3D_BUILD_JOBS:-5}" libs/d3d12/d3d12.dll libs/d3d12core/d3d12core.dll
bash "$root/tools/vkd3d/package_ludashi_experiment.sh" "$qsa" "$stage/win64" \
    "$toolchain/bin/llvm-readobj" "$root/turnip_workdir/VKD3D-RE9Exp01-x64.wcp"

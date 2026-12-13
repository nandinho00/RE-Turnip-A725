#!/usr/bin/env bash
# The author's patch is supplied separately. Never modifies the original.
set -euo pipefail
repo=$(cd -- "$(dirname -- "$0")" && pwd)
patch=$(realpath -- "${1:?Usage: bash apply-local.sh ORIGINAL_PATCH NEW_OUTPUT_DIRECTORY full|umax-only}")
out=${2:?Specify a new output directory}
mode=${3:?Specify full or umax-only}
expected=ce3b348fd7c60a12fbd62b34d71ca55f4ab0303204800fee7e5777de27f73bc4
[[ $(sha256sum <"$patch" | cut -d' ' -f1) == "$expected" ]] || { echo 'Patch SHA-256 differs from the audited input.' >&2; exit 2; }
case "$mode" in
    full) flags=() ;;
    umax-only) flags=(--exclude=src/vulkan/runtime/vk_pipeline.c) ;;
    *) echo 'Select full or umax-only.' >&2; exit 2 ;;
esac
bash "$repo/prepare.sh" "$out"
cd -- "$out/src"
git apply --check "${flags[@]}" "$patch"
git apply "${flags[@]}" "$patch"

#!/usr/bin/env bash
set -euo pipefail
root=$(cd "$(dirname "$0")/../.." && pwd)
repo=${1:-/workspace/vkd3d-proton}
toolchain=${2:-/tmp/a725-llvm-mingw}
stage=${3:-"$root/turnip_workdir/vkd3d-ludashi-base"}
rev=91320c71a02fcd8852d427c73c8e7cd2351cdb14
source "$root/turnip_workdir/cloud-tools/activate.sh"
export PATH="$toolchain/bin:$PATH"
repo=$(realpath "$repo")
stage=$(realpath -m "$stage")
source_tree="$stage/source"
if [[ ! -f "$source_tree/.re9-base-ready" ]]; then
    mkdir -p "$stage"
    source_tree=$(mktemp -d "$stage/source.XXXXXX")
    git -C "$repo" archive "$rev" | tar -xf - -C "$source_tree"
    # Use precisely the gitlinks from the archived tree, recursively.
    export VKD3D_SOURCE_TREE="$source_tree"
    archive_submodules() {
        local checkout=$1 commit=$2 prefix=$3 mode type hash path
        while IFS=$'\t' read -r entry path; do
            read -r mode type hash <<< "$entry"
            [[ $mode == 160000 ]] || continue
            mkdir -p "$VKD3D_SOURCE_TREE/$prefix$path"
            git -C "$checkout/$path" archive "$hash" |
                tar -xf - -C "$VKD3D_SOURCE_TREE/$prefix$path"
            archive_submodules "$checkout/$path" "$hash" "$prefix$path/"
        done < <(git -C "$checkout" ls-tree -r "$commit")
    }
    archive_submodules "$repo" "$rev" ""
    git -C "$source_tree" init -q
    git -C "$source_tree" fetch -q --depth=1 "$repo" "$rev"
    git -C "$source_tree" reset -q --mixed FETCH_HEAD
    git -C "$source_tree" apply "$root/patches/vkd3d/0001-handle-meta-index-tracking-allocation-failure.patch"
    printf '%s\n' "$rev" > "$source_tree/.re9-base-ready"
    mv -T "$source_tree" "$stage/source"
    source_tree="$stage/source"
fi

for arch in ${VKD3D_BUILD_ARCHES:-win64 arm64x}; do
    case "$arch" in
        win64|arm64x) ;;
        *) exit 2 ;;
    esac
    build="$stage/$arch"
    if [[ ! -f "$build/build.ninja" ]]; then
        meson setup "$build" "$source_tree" --cross-file "$source_tree/build-$arch.txt" \
            -Dbuildtype=release -Denable_tests=false -Denable_extras=false
    fi
    ninja -C "$build" -j "${VKD3D_BUILD_JOBS:-5}" libs/d3d12/d3d12.dll libs/d3d12core/d3d12core.dll
done

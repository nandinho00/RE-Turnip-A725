#!/usr/bin/env bash
# Run on a fresh, indexed EXP21 worktree with the original host tools activated.
set -euo pipefail
here=$(cd "$(dirname "$0")" && pwd)
case ${1:-} in A|B|C) variant=$1;; *) echo "Usage: $0 A|B|C /path/to/mesa /path/to/android-ndk-r29" >&2; exit 2;; esac
mesa=$(realpath "$2")
ndk=$(realpath "$3")
cd "$mesa"
test "$(git write-tree)" = d47a210f5f45233339eed1ca0f6d94a58665421b
git diff --quiet
git apply --index "$here/MR-$variant.patch"
test "$(git write-tree)" = "$(awk '/^Mesa-tree / {print $2}' "$here/MR-$variant.txt")"
export PATH="$ndk/toolchains/llvm/prebuilt/linux-x86_64/bin:$PATH"
export MESA_GIT_SHA1_OVERRIDE=1c87c60187064c60a10378fa79e20debf0941f97
export CFLAGS="-D__ANDROID__ -Wno-error -Wno-error=gnu-empty-initializer -Wno-gnu-empty-initializer -Wno-deprecated-declarations -Wno-incompatible-pointer-types-discards-qualifiers -Wno-incompatible-pointer-types"
export CXXFLAGS="$CFLAGS"
export LDFLAGS="-fuse-ld=lld"
# Keep the indexed cross-file intact if the NDK is installed elsewhere.
build="$mesa/build-MR-$variant"
test ! -e "$build"
cross="$mesa/MR-$variant-cross.txt"
test ! -e "$cross"
sed "s|/workspace/RE-Turnip-A725/turnip_workdir/android-ndk-r29|$ndk|g" android-aarch64.txt > "$cross"
meson setup "$build" --cross-file "$cross" --native-file native.txt --buildtype release \
    --prefix="$build/install" --libdir lib --strip -Dplatforms=android -Dvideo-codecs= \
    -Dplatform-sdk-version=36 -Dandroid-stub=true -Dgallium-drivers= -Dvulkan-drivers=freedreno \
    -Dvulkan-beta=true -Dfreedreno-kmds=kgsl -Degl=disabled -Dandroid-libbacktrace=disabled
ninja -C "$build" -j5 src/freedreno/vulkan/libvulkan_freedreno.so
python3 "$here/package.py" "$variant" "$build" "$ndk" "$build"

#!/usr/bin/env bash
# Run the intact LOCAL4 reference; never writes to a prior checkout.
set -euo pipefail
repo=$(cd -- "$(dirname -- "$0")" && pwd)
patch=$(realpath -- "${1:?Usage: ANDROID_NDK=/path/r30 bash build-reference.sh ORIGINAL_PATCH NEW_DIR}")
out=${2:?New output directory required}
: "${ANDROID_NDK:?Set ANDROID_NDK to r30.0.16248370}"
: "${MESA_PACKAGECACHE:?Set MESA_PACKAGECACHE to the locked local wrap archive directory}"
ndk=$(cd "$ANDROID_NDK/toolchains/llvm/prebuilt/linux-x86_64/bin" && pwd)
grep -qx 'Pkg.Revision = 30.0.16248370' "$ANDROID_NDK/source.properties"
[[ "$(meson --version)" == 1.12.1 && "$(ninja --version)" == 1.12.1 ]]
(cd "$MESA_PACKAGECACHE"; sha256sum -c "$repo/wrap-cache.sha256")
bash "$repo/apply-local.sh" "$patch" "$out" full
out=$(cd "$out" && pwd)
mkdir -p "$out/src/subprojects/packagecache"
while read -r sha file; do cp -- "$MESA_PACKAGECACHE/$file" "$out/src/subprojects/packagecache/$file"; done <"$repo/wrap-cache.sha256"
cat >"$out/android-api33.txt" <<CFG
[binaries]
ar = '$ndk/llvm-ar'
c = ['$ndk/aarch64-linux-android33-clang']
cpp = ['$ndk/aarch64-linux-android33-clang++', '-fno-exceptions', '-fno-unwind-tables', '-fno-asynchronous-unwind-tables', '--start-no-unused-arguments', '-static-libstdc++', '--end-no-unused-arguments']
c_ld = '$ndk/ld.lld'
cpp_ld = '$ndk/ld.lld'
strip = '$ndk/llvm-strip'
pkg-config = ['env', 'PKG_CONFIG_LIBDIR=$ndk/pkg-config', '/usr/bin/pkg-config']

[host_machine]
system = 'android'
cpu_family = 'aarch64'
cpu = 'armv8'
endian = 'little'
CFG
export MESA_GIT_SHA1_OVERRIDE=a2307d8adfda9deafc7bd42ea0d915fb52edc094
meson setup "$out/build" "$out/src" --cross-file "$out/android-api33.txt" \
  --buildtype=release --strip --wrap-mode=nodownload \
  -Dplatforms=android -Dvideo-codecs= -Dplatform-sdk-version=37 -Dandroid-stub=true \
  -Dgallium-drivers= -Dvulkan-drivers=freedreno -Dvulkan-beta=true -Dfreedreno-kmds=kgsl \
  -Degl=disabled -Dandroid-libbacktrace=disabled
ninja -C "$out/build" -j "${JOBS:-8}" src/freedreno/vulkan/libvulkan_freedreno.so
# The original AdrenoTools package has libvulkan_freedreno.so as ZIP entry,
# but vulkan.adreno.so as DT_SONAME. Match it with a link-only adjustment.
rule='-Wl,-soname,libvulkan_freedreno.so'
[[ $(grep -cF -- "$rule" "$out/build/build.ninja") == 1 ]]
sed -i 's/-Wl,-soname,libvulkan_freedreno\.so/-Wl,-soname,vulkan.adreno.so/' "$out/build/build.ninja"
ninja -C "$out/build" src/freedreno/vulkan/libvulkan_freedreno.so
"$ndk/llvm-strip" --strip-unneeded --remove-section=.comment \
    -o "$out/libvulkan_freedreno.so" "$out/build/src/freedreno/vulkan/libvulkan_freedreno.so"

#!/usr/bin/env bash
# Maintainer build of the public control. It is not the LOCAL4 build.
set -euo pipefail
out=$(cd -- "${1:?Usage: ANDROID_NDK=/path/to/ndk bash build-android.sh PREPARED_DIRECTORY}" && pwd)
: "${ANDROID_NDK:?Set ANDROID_NDK to an Android NDK installation}"
ndk=$(cd -- "$ANDROID_NDK/toolchains/llvm/prebuilt/linux-x86_64/bin" && pwd)
mkdir -- "$out/control-config" # Never overwrite a prior configuration.
cat >"$out/control-config/android.txt" <<CFG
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
meson setup "$out/build-android" "$out/src" --cross-file "$out/control-config/android.txt" \
    --buildtype=release --strip --wrap-mode="${MESA_WRAP_MODE:-default}" \
    -Dplatforms=android -Dvideo-codecs= -Dplatform-sdk-version=36 -Dandroid-stub=true \
    -Dgallium-drivers= -Dvulkan-drivers=freedreno -Dvulkan-beta=true -Dfreedreno-kmds=kgsl \
    -Degl=disabled -Dandroid-libbacktrace=disabled
ninja -C "$out/build-android" -j "${JOBS:-8}" src/freedreno/vulkan/libvulkan_freedreno.so

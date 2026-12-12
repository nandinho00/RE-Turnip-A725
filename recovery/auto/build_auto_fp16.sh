#!/usr/bin/env bash
# Build the extracted Auto revision in a separate tree with the FP16 fix.
set -euo pipefail
root=$(cd "$(dirname "$0")/../.." && pwd)
work="$root/turnip_workdir"
auto="$work/mesa-auto"
source "$work/cloud-tools/activate.sh"
ndk="$work/android-ndk-r29/toolchains/llvm/prebuilt/linux-x86_64/bin"
export PATH="$work/bin:$ndk:$PATH"
export MESA_GIT_SHA1_OVERRIDE=844d7f8b8f283476bc8fea7c07a40fab708e97f3
export CFLAGS="-Wno-error=gnu-empty-initializer -Wno-incompatible-pointer-types-discards-qualifiers -Wno-incompatible-pointer-types"
export CXXFLAGS="-Wno-error=gnu-empty-initializer"
if [[ ! -f "$auto/meson.build" ]]; then
    archive=$(mktemp)
    trap 'rm -f -- "$archive"' EXIT
    repo=https://gitlab.freedesktop.org/PixelyIon/mesa
    curl -fsSL --retry 2 "$repo/-/archive/$MESA_GIT_SHA1_OVERRIDE/mesa-$MESA_GIT_SHA1_OVERRIDE.tar.gz" -o "$archive"
    mkdir -p "$auto"
    tar -xzf "$archive" -C "$auto" --strip-components=1
fi
cd "$auto"
patch="$root/patches/re-a725/0001-nir-fix-fp16-ffma-constant-folding.patch"
if ! git apply --reverse --check "$patch" 2>/dev/null; then
    git apply "$patch"
fi
patch="$root/tools/exp21/auto_timestamp_errors.patch"
if ! git apply --reverse --check "$patch" 2>/dev/null; then
    git apply "$patch"
fi
# NDK compatibility changes used by the Banner build.
sed -i 's/typedef const native_handle_t\* buffer_handle_t;/typedef void* buffer_handle_t;/g' include/android_stub/cutils/native_handle.h
sed -i 's/, hnd->handle/, (void *)hnd->handle/g' src/util/u_gralloc/u_gralloc_fallback.c
sed -i -E 's/([a-z_]+)->handle->/((const native_handle_t *)\1->handle)->/g' src/vulkan/runtime/vk_android.c
sed -i '/-Werror=gnu-empty-initializer/d' meson.build
if [[ ! -f build-android-aarch64/build.ninja ]]; then
    mkdir -p subprojects/packagecache
    cp -n "$work/mesa/subprojects/packagecache/"* subprojects/packagecache/
    meson setup build-android-aarch64 --cross-file "$work/mesa/android-aarch64.txt" \
        --native-file "$work/mesa/native.txt" -Dbuildtype=release -Dplatforms=android \
        -Dvideo-codecs= -Dplatform-sdk-version=35 -Dandroid-stub=true -Dgallium-drivers= \
        -Dvulkan-drivers=freedreno -Dvulkan-beta=true -Dfreedreno-kmds=kgsl \
        -Degl=disabled -Dandroid-libbacktrace=disabled
fi
ninja -C build-android-aarch64 -j 12 src/freedreno/vulkan/libvulkan_freedreno.so

python3 - "$work" "$ndk" <<'PY'
import json
from pathlib import Path
import subprocess
import sys
from tempfile import TemporaryDirectory
from zipfile import ZIP_DEFLATED, ZipFile

work, ndk = map(Path, sys.argv[1:])
source = work / "mesa-auto/build-android-aarch64/src/freedreno/vulkan/libvulkan_freedreno.so"
output = work / "RE-Turnip-A725-EXP22-Auto-FP16.zip"
meta = dict(schemaVersion=1, name="RE-Turnip A725 EXP22 Auto FP16",
            author="RE-Turnip A725", driverVersion="26.0.0-devel",
            description="PixelyIon Auto 844d7f8b8f with FP16 FFMA and KGSL timestamp error fixes",
            libraryName="vulkan.ad07XX.so", packageVersion="22")
with TemporaryDirectory() as stage:
    binary = Path(stage) / meta["libraryName"]
    subprocess.run([ndk / "llvm-strip", "--strip-unneeded", "-o", binary, source], check=True)
    data = binary.read_bytes()
    symbols = subprocess.check_output([ndk / "llvm-readelf", "--dyn-syms", binary], text=True)
    assert data[:6] == b"\x7fELF\x02\x01" and data[18:20] == b"\xb7\x00"
    assert b"844d7f8b8f" in data and b"KGSL timestamp wait failed:" in data
    assert any(line.endswith(" HMI") for line in symbols.splitlines())
    with ZipFile(output, "w", ZIP_DEFLATED, compresslevel=9) as archive:
        archive.write(binary, meta["libraryName"])
        archive.writestr("meta.json", json.dumps(meta, indent=2) + "\n")
with ZipFile(output) as archive:
    assert archive.testzip() is None
print(output)
PY

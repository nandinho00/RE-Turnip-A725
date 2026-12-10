#!/usr/bin/env bash
# Build an isolated graphics variant without replacing the EXP22 ZIP.
set -euo pipefail
root=$(cd "$(dirname "$0")/../.." && pwd)
work="$root/turnip_workdir"
auto="$work/mesa-auto"
patches=("$root/tools/exp22/qsa_nonuniform.patch")
variant=23
if [[ ${1:-} == --gmem-register-wait ]]; then
    patches+=("$root/tools/exp24/gmem_register_wait.patch")
    variant=24
fi
source "$work/cloud-tools/activate.sh"
export MESA_GIT_SHA1_OVERRIDE=844d7f8b8f283476bc8fea7c07a40fab708e97f3
ndk="$work/android-ndk-r29/toolchains/llvm/prebuilt/linux-x86_64/bin"
git -C "$auto" apply --check "${patches[@]}"
git -C "$auto" apply "${patches[@]}"
trap 'git -C "$auto" apply --reverse "${patches[@]}"' EXIT
ninja -C "$auto/build-android-aarch64" src/freedreno/vulkan/libvulkan_freedreno.so
python3 - "$work" "$ndk" "$variant" <<'PY'
import json
from pathlib import Path
import subprocess
import sys
from tempfile import TemporaryDirectory
from zipfile import ZIP_DEFLATED, ZipFile

work, ndk = map(Path, sys.argv[1:3])
variant = sys.argv[3]
with ZipFile(work / "reference-exp22/RE-Turnip-A725-EXP22-Auto-FP16.zip") as base:
    meta = json.loads(base.read("meta.json"))
meta.update(name="RE-Turnip A725 EXP23 Auto NonUniform",
            description=meta["description"] + "; exact QSA NonUniform repair",
            packageVersion="23")
source = work / "mesa-auto/build-android-aarch64/src/freedreno/vulkan/libvulkan_freedreno.so"
output = work / "RE-Turnip-A725-EXP23-Auto-NonUniform.zip"
if variant == "24":
    meta.update(name="RE-Turnip A725 EXP24 Rendering Fix",
                description=meta["description"] + "; FD725 GMEM 3D blit register wait",
                packageVersion="24")
    output = work / "RE-Turnip-A725-EXP24-Rendering-Fix.zip"
with TemporaryDirectory() as directory:
    binary = Path(directory) / meta["libraryName"]
    subprocess.run([ndk / "llvm-strip", "--strip-unneeded", "-o", binary, source], check=True)
    data = binary.read_bytes()
    assert data[:6] == b"\x7fELF\x02\x01" and data[18:20] == b"\xb7\x00"
    assert b"844d7f8b8f" in data
    with ZipFile(output, "w", ZIP_DEFLATED, compresslevel=9) as archive:
        archive.write(binary, meta["libraryName"])
        archive.writestr("meta.json", json.dumps(meta, indent=2) + "\n")
with ZipFile(output) as archive:
    assert archive.testzip() is None
print(output)
PY

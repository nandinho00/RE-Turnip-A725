#!/usr/bin/env python3
"""Package the gameplay build in the EXP10 Android HAL archive format."""
import json
from pathlib import Path
import subprocess
import sys
from tempfile import TemporaryDirectory
from zipfile import ZIP_DEFLATED, ZipFile

work = Path(sys.argv[1]).resolve()
with ZipFile(work / "RE-Turnip-A725-EXP10.zip") as baseline:
    meta = json.loads(baseline.read("meta.json"))
meta.update(name="RE-Turnip A725 EXP21 Gameplay Compatibility",
            description=meta["description"] + "; diagnostic GPU commands disabled by default",
            packageVersion="21")
source = work / "mesa/build-android-aarch64/src/freedreno/vulkan/libvulkan_freedreno.so"
ndk = work / "android-ndk-r29/toolchains/llvm/prebuilt/linux-x86_64/bin"
output = work / "RE-Turnip-A725-EXP21-Gameplay-Compatibility.zip"
with TemporaryDirectory() as staging:
    binary = Path(staging) / meta["libraryName"]
    subprocess.run([ndk / "llvm-strip", "--strip-unneeded", "-o", binary, source], check=True)
    data = binary.read_bytes()
    if (data[:6] != b"\x7fELF\x02\x01" or data[18:20] != b"\xb7\x00" or
            b"EXP21 GAMEPLAY ACTIVE" not in data):
        raise RuntimeError("Expected an Android ARM64 gameplay build")
    with ZipFile(output, "w", ZIP_DEFLATED, compresslevel=9) as archive:
        archive.write(binary, meta["libraryName"])
        archive.writestr("meta.json", json.dumps(meta, indent=2) + "\n")
with ZipFile(output) as archive:
    if archive.testzip():
        raise RuntimeError(f"Invalid archive {output}")
print(output)

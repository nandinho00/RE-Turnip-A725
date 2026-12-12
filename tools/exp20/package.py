#!/usr/bin/env python3
"""Package the instrumented driver with the EXP10 Winlator archive layout."""
import json
import subprocess
import sys
from pathlib import Path
from tempfile import TemporaryDirectory
from zipfile import ZIP_DEFLATED, ZipFile

work = Path(sys.argv[1]).resolve()
with ZipFile(work / "RE-Turnip-A725-EXP10.zip") as baseline:
    meta = json.loads(baseline.read("meta.json"))
meta.update(
    name="RE-Turnip A725 EXP20 Pipeline Return Fix",
    description=meta["description"] + "; safe binary IR3 disassembly and native pipeline result",
    packageVersion="20",
)
contract = sys.argv[2:] == ["--contract-capture"]
if contract:
    meta.update(
        name="RE-Turnip A725 EXP20 Visibility Contract Capture",
        description=meta["description"] + "; opt-in submission-correlated capture, UMax64 off",
        packageVersion="20",
    )
ndk = work / "android-ndk-r29/toolchains/llvm/prebuilt/linux-x86_64/bin"
source = work / "mesa/build-android-aarch64/src/freedreno/vulkan/libvulkan_freedreno.so"
output = work / ("RE-Turnip-A725-EXP20-Visibility-Contract-Capture.zip" if contract else
                 "RE-Turnip-A725-EXP20-Pipeline-Return-Fix.zip")
with TemporaryDirectory() as staging:
    binary = Path(staging) / meta["libraryName"]
    subprocess.run([ndk / "llvm-strip", "--strip-unneeded", "-o", binary, source], check=True)
    with ZipFile(output, "w", ZIP_DEFLATED, compresslevel=9) as archive:
        archive.write(binary, meta["libraryName"])
        archive.writestr("meta.json", json.dumps(meta, indent=2) + "\n")
with ZipFile(output) as archive:
    if archive.testzip() is not None:
        raise RuntimeError(f"Invalid archive {output}")
print(output)

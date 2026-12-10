#!/usr/bin/env python3
"""Package an open-source VKD3D DLL pair for the Ludashi system32 slot."""
import argparse
import hashlib
import json
from pathlib import Path
import re
import subprocess
import tarfile
from tempfile import TemporaryDirectory

parser = argparse.ArgumentParser(description=__doc__)
parser.add_argument("arch", choices=("x64", "arm64x"))
parser.add_argument("d3d12", type=Path)
parser.add_argument("d3d12core", type=Path)
parser.add_argument("readobj", type=Path)
parser.add_argument("output", type=Path)
args = parser.parse_args()

machines = {"x64": "IMAGE_FILE_MACHINE_AMD64", "arm64x": "IMAGE_FILE_MACHINE_ARM64X"}
payload = {
    "system32/d3d12.dll": (args.d3d12, {"D3D12CreateDevice", "D3D12GetInterface"}),
    "system32/d3d12core.dll": (args.d3d12core, {"D3D12GetInterface", "D3D12SDKVersion"}),
}
raw = {}
for name, (path, required) in payload.items():
    info = subprocess.check_output([args.readobj, "--file-headers", "--coff-exports", path], text=True)
    exports = set(re.findall(r"^\s*Name: (\S+)", info, re.M))
    if machines[args.arch] not in info or not required <= exports:
        parser.error(f"Unexpected machine type or missing exports in {path}")
    if args.arch == "arm64x" and "IMAGE_FILE_MACHINE_ARM64EC" not in info:
        parser.error(f"Missing ARM64EC view in {path}")
    raw[name] = path.read_bytes()

profile = {
    "type": "VKD3D",
    "versionName": f"RE9Base01-91320c7-{args.arch}",
    "versionCode": 1,
    "description": "Open VKD3D-Proton baseline for EXP22; native Vulkan feature checks",
    "files": [
        {"source": name, "target": "${system32}/" + Path(name).name} for name in payload
    ],
}
if args.output.exists():
    parser.error(f"Output already exists: {args.output}")

with TemporaryDirectory(dir=args.output.parent) as temp:
    base = Path(temp)
    manifest = base / "profile.json"
    manifest.write_text(json.dumps(profile, indent=2) + "\n")
    archive_path = base / "payload.tar"
    candidate = base / "candidate.wcp"
    with tarfile.open(archive_path, "w") as archive:
        archive.add(manifest, arcname="profile.json")
        for name, (path, _) in payload.items():
            archive.add(path, arcname=name)
    subprocess.run(["zstd", "-q", "-19", archive_path, "-o", candidate], check=True)
    with subprocess.Popen(["zstd", "-qdc", candidate], stdout=subprocess.PIPE) as decompressed:
        with tarfile.open(fileobj=decompressed.stdout, mode="r|") as archive:
            assert archive.next().name == "profile.json"
            assert json.load(archive.extractfile(archive.members[-1])) == profile
            for name in payload:
                entry = archive.next()
                assert entry.name == name and archive.extractfile(entry).read() == raw[name]
            assert archive.next() is None
        decompressed.stdout.read()
        if decompressed.wait() != 0:
            raise RuntimeError("WCP decompression failed")
    candidate.rename(args.output)
print(hashlib.sha256(args.output.read_bytes()).hexdigest(), args.output)

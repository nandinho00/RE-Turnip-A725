#!/usr/bin/env bash
# Match the known-good QSA envelope while replacing the x64 DLL pair.
set -euo pipefail
qsa=$(realpath "$1")
build=$(realpath "$2")
readobj=$(realpath "$3")
output=$(realpath -m "$4")
[[ ! -e "$output" ]] || { echo "Already exists: $output" >&2; exit 1; }
stage=$(mktemp -d "$(dirname "$output")/.re9-wcp.XXXXXX")
trap 'rm -rf -- "$stage"' EXIT
mkdir -m 0755 "$stage/system32" "$stage/syswow64"
for name in d3d12 d3d12core; do
    install -m 0755 "$build/libs/$name/$name.dll" "$stage/system32/$name.dll"
    tar -xOf "$qsa" "syswow64/$name.dll" > "$stage/syswow64/$name.dll"
    chmod 0755 "$stage/syswow64/$name.dll"
    "$readobj" --file-headers "$stage/system32/$name.dll" > "$stage/x64-$name.txt"
    "$readobj" --file-headers "$stage/syswow64/$name.dll" > "$stage/x86-$name.txt"
    grep -q IMAGE_FILE_MACHINE_AMD64 "$stage/x64-$name.txt"
    grep -q IMAGE_FILE_MACHINE_I386 "$stage/x86-$name.txt"
done
tar -xOf "$qsa" profile.json > "$stage/template.json"
python3 - "$stage" <<'PY'
import json
from pathlib import Path
import sys
stage = Path(sys.argv[1])
profile = json.loads((stage / "template.json").read_text())
expected = [f"{directory}/{dll}.dll" for directory in ("system32", "syswow64")
            for dll in ("d3d12", "d3d12core")]
assert profile["type"] == "VKD3D" and [item["source"] for item in profile["files"]] == expected
profile["versionName"] = "3.0.1-re9exp01"
profile["versionCode"] = 1
profile["description"] = "Experimental RE9 FD725 OPTIONS11 override (x64)"
manifest = stage / "profile.json"
manifest.write_text(json.dumps(profile, indent=2) + "\n")
manifest.chmod(0o644)
assert b"RE9 experimental OPTIONS11 override" in (stage / "system32/d3d12core.dll").read_bytes()
PY
tar --format=gnu --owner=0 --group=0 --numeric-owner --no-recursion -C "$stage" -cf - \
    profile.json system32 system32/d3d12.dll system32/d3d12core.dll \
    syswow64 syswow64/d3d12.dll syswow64/d3d12core.dll |
    zstd -q -3 --check --no-content-size -o "$stage/package.wcp"
zstd -qt "$stage/package.wcp"
tar -tf "$qsa" > "$stage/qsa-members.txt"
tar -tf "$stage/package.wcp" > "$stage/members.txt"
cmp "$stage/qsa-members.txt" "$stage/members.txt"
for folder in system32 syswow64; do
    for name in d3d12 d3d12core; do
        tar -xOf "$stage/package.wcp" "$folder/$name.dll" | cmp - "$stage/$folder/$name.dll"
    done
done
tar -xOf "$stage/package.wcp" profile.json | cmp - "$stage/profile.json"
mv -- "$stage/package.wcp" "$output"
sha256sum "$output"

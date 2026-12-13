"""Package one isolated variant from an EXP21 Meson build."""
from pathlib import Path
from tempfile import TemporaryDirectory
from zipfile import ZipFile, ZIP_DEFLATED
import hashlib
import json
import re
import subprocess
import sys

out = Path(__file__).resolve().parent
variant, build_path, ndk_path = sys.argv[1:4]
build = Path(build_path)
tools = Path(ndk_path) / "toolchains/llvm/prebuilt/linux-x86_64/bin"
# Refuse packaging when the host Android flags differ from the archived build.
refdir = out.parents[2] / "recovery/exp21"
def read_options(path):
    return {o["name"]:o["value"] for o in json.loads((path/"intro-buildoptions.json").read_text())}
options = read_options(build/"meson-info")
original = read_options(refdir)
def config(path, name):
    return json.loads((path / name).read_text())

info = build/"meson-info"
# Relocating the build and NDK may change the prefix and compiler paths.
assert options.keys() == original.keys()
for name in original.keys() - {"prefix"}:
    assert options[name] == original[name], name
def dependencies(path):
    return {(dep["name"],dep["version"]) for dep in config(path,"intro-dependencies.json")}
assert dependencies(info) == dependencies(refdir)
def compilers(path):
    return {(machine,lang,c["id"],c["version"]) for machine,entries in
            config(path,"intro-compilers.json").items() for lang,c in entries.items()}
assert compilers(info) == compilers(refdir)
props = dict(A="non_fs_descriptor_prefetch_quirk",
             B="QCTDD07073560_no_ep_branch", C="alias_tex_no_gpr_reuse_quirk")
prop = props[variant]
label = f"EXP21 MR-{variant}"
header = (build / "src/freedreno/common/freedreno_devices.h").read_text()
for chip in ("0x7030002", "0xffff07030002"):
    info = re.search(chip + r'\}, "FD725", &(__info\d+)', header)[1]
    line = next(s for s in header.splitlines() if f" {info} = " in s)
    assert f".{prop}=True" in line and ".has_early_preamble=True" in line
    for other in set(props.values()) - {prop}:
        assert other not in header
    print(chip, info, prop, "True")
rules = (build / "build.ninja").read_text()
assert "-DHAVE_DL_ITERATE_PHDR" in rules and "TU_BUILD_ID_OVERRIDE" not in rules
assert "--build-id=sha1" in rules
with ZipFile(out.parents[2]/"recovery/archives/RE-Turnip-A725-EXP21-Gameplay-Compatibility.zip") as ref:
    meta = json.loads(ref.read("meta.json"))
    old = ref.read(meta["libraryName"])
assert hashlib.sha256(old).hexdigest() == "096707e98bf2222006595df587fb2b867e44227cfef0f0432edd127b100d791c"
meta.update(name=f"RE-Turnip A725 {label}", packageVersion=str(457521+"ABC".index(variant)),
            description=meta["description"]+" + "+prop)
target = (Path(sys.argv[4]) if len(sys.argv)>4 else out) / f"EXP21-MR-{variant}.zip"
with TemporaryDirectory() as tmp:
    lib = Path(tmp) / meta["libraryName"]
    subprocess.run([tools/"llvm-strip","--strip-unneeded","-o",lib,
                    build/"src/freedreno/vulkan/libvulkan_freedreno.so"],check=True)
    data = lib.read_bytes()
    assert data[:6]==old[:6] and data[16:20]==old[16:20] and b"EXP21 GAMEPLAY ACTIVE" in data
    assert (label+" gpu=%s "+prop+"=%u cache=%s").encode() in data
    assert all(s.encode() not in data for s in set(props.values()) - {prop})
    bid = re.search(r"Build ID: (\w+)",subprocess.check_output([tools/"llvm-readelf","-n",lib],text=True))[1]
    assert len(bid)==40 and bytes.fromhex(bid) not in old
    assert bid != "75020eb67747f915b68fbf72d346d28eb886911a"
    print("Build ID", bid)
    print("ELF SHA256",hashlib.sha256(data).hexdigest())
    with ZipFile(target,"w",ZIP_DEFLATED,compresslevel=9) as z:
        z.write(lib,lib.name)
        z.writestr("meta.json",json.dumps(meta,indent=2)+"\n")
with ZipFile(target) as z:
    assert z.testzip() is None and z.read(json.loads(z.read("meta.json"))["libraryName"])==data
print(hashlib.sha256(target.read_bytes()).hexdigest(),target.name)

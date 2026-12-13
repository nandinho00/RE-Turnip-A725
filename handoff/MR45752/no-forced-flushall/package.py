"""Run with python3 package.py <meson-build-dir> <NDK-r29>."""
from pathlib import Path
from zipfile import ZipFile, ZIP_DEFLATED
from tempfile import TemporaryDirectory
import hashlib, json, re, subprocess, sys

out = Path(__file__).resolve().parent
build, ndk = map(Path,sys.argv[1:])
tools = ndk / "toolchains/llvm/prebuilt/linux-x86_64/bin"
header = (build / "src/freedreno/common/freedreno_devices.h").read_text()
for chip in ("0x7030002", "0xffff07030002"):
    info = re.search(chip + r'\}, "FD725", &(__info\d+)', header)[1]
    line = next(s for s in header.splitlines() if f" {info} = " in s)
    for prop in ("non_fs_descriptor_prefetch_quirk", "QCTDD07073560_no_ep_branch",
                 "alias_tex_no_gpr_reuse_quirk", "has_early_preamble"):
        assert f".{prop}=True" in line, prop
        print(chip, info, prop, True)
rules = (build / "build.ninja").read_text()
assert "-DHAVE_DL_ITERATE_PHDR" in rules and "TU_BUILD_ID_OVERRIDE" not in rules
with ZipFile(out.parents[2]/"recovery/archives/RE-Turnip-A725-EXP21-Gameplay-Compatibility.zip") as ref:
    meta = json.loads(ref.read("meta.json"))
    old = ref.read(meta["libraryName"])
assert hashlib.sha256(old).hexdigest() == "096707e98bf2222006595df587fb2b867e44227cfef0f0432edd127b100d791c"
meta.update(name="RE-Turnip A725 EXP21 MR45752 NoForcedFlushall", packageVersion="457524",
            description="EXP21 + full MR45752. Optional TU_DEBUG=flushall. No automatic FD725 flushall.")
target = out / "EXP21-MR45752-NoForcedFlushall.zip"
with TemporaryDirectory() as tmp:
    lib = Path(tmp) / meta["libraryName"]
    subprocess.run([tools/"llvm-strip","--strip-unneeded","-o",lib,
                    build/"src/freedreno/vulkan/libvulkan_freedreno.so"],check=True)
    data = lib.read_bytes()
    assert data[:6]==old[:6] and data[16:20]==old[16:20] and b"EXP21 GAMEPLAY ACTIVE" in data
    bid = re.search(r"Build ID: (\w+)",subprocess.check_output([tools/"llvm-readelf","-n",lib],text=True))[1]
    assert len(bid)==40 and bytes.fromhex(bid) not in old
    assert b"flushall\0" in data and b"TU_DEBUG\0" in data
    for report in [out.parent / "verification.txt", *(out.parent / "isolated").glob("MR-*.txt")]:
        assert bid not in report.read_text()
    print("Build ID", bid)
    print("ELF SHA256",hashlib.sha256(data).hexdigest())
    with ZipFile(target,"w",ZIP_DEFLATED,compresslevel=9) as z:
        z.write(lib,lib.name)
        z.writestr("meta.json",json.dumps(meta,indent=2)+"\n")
with ZipFile(target) as z:
    assert z.testzip() is None and z.read(json.loads(z.read("meta.json"))["libraryName"])==data
print(hashlib.sha256(target.read_bytes()).hexdigest(),target.name)

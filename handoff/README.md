# RE Engine on Adreno 725 — developer research handoff
Date: 2026-12-12. Experimental research, not an upstream-ready fix.

## Start here
Target: POCO F5, Snapdragon 7+ Gen 2 / Adreno 725, Android, Winlator, Wine/VKD3D-Proton, Resident Evil Requiem (RE9). Goal: correct scene rendering and progress into gameplay before performance tuning. Characters and some objects have rendered while ground and much of the environment remain absent. We seek help identifying the underlying compiler/resource/synchronization issue, not a capability spoof as a production solution.

* [Recovered original Turnip sources and build instructions](../recovery/README.md)
* [Exact recovered EXP21 delta](../recovery/exp21.patch)
* [Original EXP21 archive](../recovery/archives/RE-Turnip-A725-EXP21-Gameplay-Compatibility.zip)
* [R09 VKD3D source transformation](https://github.com/nandinho00/RE-VKD3D-A725/blob/e05522a05235cbf7a6a070b67027f355c36670a9/tools/apply_r01.py)
* [R09 build workflow](https://github.com/nandinho00/RE-VKD3D-A725/blob/e05522a05235cbf7a6a070b67027f355c36670a9/.github/workflows/build.yml)
* [Experiment ledger](EXPERIMENTS.md)

## Provenance and reproducibility
Mesa base 1c87c60187064c60a10378fa79e20debf0941f97; recovered final tree d47a210f5f45233339eed1ca0f6d94a58665421b. Recovery commit 76d3312a9b72f7b120a42d395a7fbdb2bd6570c1. Original ZIP SHA256 b2fe46bf09826a9a3b8058ace6773bca37beb47ba056ce876b997129b21c0cba; stripped Vulkan ELF SHA256 096707e98bf2222006595df587fb2b867e44227cfef0f0432edd127b100d791c. Recovery report verifies tree restoration and stripping an existing ELF, NOT a clean reproducible build or original build attestation. NDK r29, Clang 21.0.0. Follow recovery/README.md; root workflow is not the EXP21 build. Do not reapply transformation scripts to the exact recovered tree.
VKD3D upstream 91320c71a02fcd8852d427c73c8e7cd2351cdb14; R09 pinned commit e05522a05235cbf7a6a070b67027f355c36670a9. The source transformation is published and was inspected for this handoff. Cloud's older VKD3D deltas are separate from R01–R13.

## Key runtime observation
Historical tester observations with R05–R09 and a driver believed to be EXP21 (exact loaded ELF not authenticated):
| Skip suspect 1 | Skip suspect 2 | Observed behavior |
|---|---|---|
| 0 | 0 | Freeze before menu |
| 0 | 1 | Freeze before menu |
| 1 | 0 | Menu scenes render, freeze on transition or before gameplay |
| 1 | 1 | Gameplay reached; characters, hair, clothing and some objects render; menu scenes and much environment missing |
Skipping a dispatch is diagnostic isolation, not a shader fix. The skipped dispatch may be essential to visibility/culling or other outputs; the precise role is not established. Revalidate this matrix with the original EXP21 ZIP and authenticated loaded ELF.

```ini
VKD3D_RE9_A725_BYPASS=1
VKD3D_RE9_SKIP_SUSPECT=1
VKD3D_RE9_SKIP_SUSPECT2=1
VKD3D_SHADER_MODEL=6_6
VKD3D_DEBUG=info
```
Change only the two skip flags for the matrix. Optional separate diagnostics: VKD3D_CONFIG=breadcrumbs, VKD3D_RE9_SUBGROUP_MIN=1, VKD3D_RE9_FRESH_SHADER=1. Record exact environment, game build, Wine version, driver ELF hash and loaded DLL hash. Avoid flushall as a permanent solution. R09 OPTIONS11 override only changes the reported capability for RE9/A725; it does not implement native atomic64 or software emulation.

## Shader evidence
Historical R04 dump analysis (direct SPIR-V instruction parsing, not formal validation or DXIL disassembly):
| Hash | Local size | Loops | Control barriers | Subgroup instructions | 32-bit atomic instructions |
|---|---|---:|---:|---:|---:|
| d4a17001fc5d0f80 | 32x1x1 | 10 | 5 | 75 | 22 |
| b677d48c0873c782 | 32x1x1 | 11 | 1 | 80 | 20 |
Both contain two OpAtomicCompareExchange with QueueFamily scope (5) and relaxed equal/unequal semantics (0). Both have a control barrier with Workgroup execution scope, QueueFamily memory scope and semantics 0x948. No direct 64-bit atomic result types were found in these two modules. This does not rule out atomic64 requirements elsewhere. Historical R08 logs recorded fresh compilation and requested subgroup 64 for both; a breadcrumb stopped at a 256x1x1 dispatch associated with b677d48c0873c782, followed by VK_ERROR_DEVICE_LOST (-4). A breadcrumb is a localization clue, not proof of root cause.
Raw game shader dumps are not redistributed here; share privately only if authorized. The counts above are from historical local analysis and have not been independently rerun for this handoff.

## Questions for Mesa developers
1. Could the interaction between local size 32 and physical wave64, subgroup lowering, or divergent loop progress explain the observed hangs?
2. Can the visibility/indirect dispatch outputs be inspected without skipping the shaders?
3. Could SSBO descriptor range limits or descriptor lowering explain missing geometry? Global SSBO emulation caused early failure in historical tests; a selective coherent implementation remains unvalidated.
4. Is the existing half-wave lowering appropriate for FD725, and how should its capability exposure and IR3 behavior be validated independently of mesh emulation?
5. Which minimal KGSL/IR3 diagnostics would distinguish shader non-progress from descriptor/addressing faults?
No claim that mesh shaders, SSBO, atomic64, or wave size are established root causes.

## Important test integrity issue
Several BR01–BR04.1 builds used the original workflow instead of the intended experimental workflow. Their runtime results cannot establish whether those patches work. The corrected BR04.1 build failed while applying the mesh patch to tu_cmd_buffer.h, tu_pipeline.cc and tu_shader.cc; half-wave was not reached. Keep all experimental branches, but do not merge them into the baseline. QSA integration is not pursued. No main branch changes are part of this handoff.

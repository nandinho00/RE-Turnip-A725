# Experiment ledger
Status labels: **implemented** = source change exists in historical project; **observed** = tester/log observation, not necessarily authenticated driver; **unvalidated** = no reliable functional result. Historical entries are not a fresh audit of every commit.

## Turnip
Original archives and historical documentation are in [recovery](../recovery/README.md).
| Stage | Change | Status |
|---|---|---|
| EXP07 | FP16 NIR constant folding | Archived |
| EXP08 | UBWC experiment | Archived |
| EXP09 | sysmem experiment | Archived |
| EXP10 | FD725 cache changes | Archived |
| EXP11–20 | visibility, readback, KGSL, shader repair and indirect dispatch investigations | Archived; see recovery and original docs |
| EXP21 | gameplay compatibility, tracing disabled by default | Original tree and archive recovered |
| EXP22 | Auto Mesa 844d7f8b8f283476bc8fea7c07a40fab708e97f3 + FP16 | Archived; historical incomplete rendering |
| EXP23 | Auto NonUniform | Archived; no confirmed visual improvement |
| EXP24 | rendering/GMEM wait investigation | Archived; no confirmed visual improvement |
| EXP25 | comparison documentation | No dedicated ZIP recovered |
| BR01 | SSBO lowering diagnostic | Invalidated runtime test |
| BR02 | Banner compute mesh emulation | Invalidated runtime test |
| BR04 | Banner half-wave lowering plus mesh | Invalidated runtime test |
| BR04.1 | subgroup diagnostics | Corrected build failed before half-wave |

Historical branches: [BR02](https://github.com/nandinho00/RE-Turnip-A725/tree/BR02-Banner-Mesh-A725), [BR04](https://github.com/nandinho00/RE-Turnip-A725/tree/BR04-Banner-HalfWave-A725), [BR04.1](https://github.com/nandinho00/RE-Turnip-A725/tree/BR04.1-HalfWave-Diagnostics). [Failed build](https://github.com/nandinho00/RE-Turnip-A725/actions/runs/48764296835).
The earlier Cloud-Recovery reconstruction differed from the original in four files; after applying the contract stage, 85 lines still differed in three files. See [delta](../recovery/after-contract.diff). No visual effect is established.

## VKD3D
| Stage | Implementation | Result |
|---|---|---|
| R01 | OPTIONS11 capability override | Allowed startup in historical tests; not atomic64 emulation |
| R02 | Timeline diagnostics and breadcrumbs | Device lost localization |
| R03 | Optional broad compute barriers | No confirmed fix |
| R04 | First suspect dispatch skip | Menu rendering observed |
| R05 | Second suspect dispatch skip | Partial gameplay observed |
| R06 | Request smallest legal subgroup | 64 on historical driver |
| R07 | Pipeline metadata logging | Diagnostic |
| R08 | Fresh targeted DXIL translation, bypass cached module identifiers | No confirmed fix |
| R09 | Optional clamp-wave/fair-scheduling translator quirks | Reference baseline |
| R10 | Descriptor QA build | Instrumented run failed early; Qualcomm path showed raw 64-bit load/store translation errors in historical logs |
| R11 / R11.1 | Targeted memory barrier quirks | No confirmed visual fix |
| R12 | Disable optimization for two shaders | No confirmed fix |
| R13 | Strengthen two CAS operations per shader | Applied in logs; no confirmed fix, formal SPIR-V validation pending |

Source references: [R09](https://github.com/nandinho00/RE-VKD3D-A725/tree/e05522a05235cbf7a6a070b67027f355c36670a9), [R10](https://github.com/nandinho00/RE-VKD3D-A725/tree/R10-Geometry-Diagnostics), [R11](https://github.com/nandinho00/RE-VKD3D-A725/tree/R11-Shader-Memory), [R11.1](https://github.com/nandinho00/RE-VKD3D-A725/tree/R11.1-Shader-Memory), [R12](https://github.com/nandinho00/RE-VKD3D-A725/tree/R12-Shader-Optimization), [R13](https://github.com/nandinho00/RE-VKD3D-A725/tree/R13-Atomic-Memory).
Later VKD3D tests do not establish behavior with an authenticated original EXP21. QSA third-party binaries are excluded from proposed integration.

## Next validation
Authenticate original EXP21 and R09, repeat four skip combinations, collect first failure with breadcrumbs separately, then isolate half-wave and descriptor/SSBO experiments one at a time. Verify patch application, binary identity, loaded library and runtime markers before accepting a result. Preserve original recovery and main branches. Do not treat capability overrides or skipped dispatches as upstream fixes.

## NX01 — Half-Wave
[Source audit and deferred matrix](NX01.md). Tester reports original EXP21
plus R09, both skips, partial gameplay with characters. DXC and VKD3D hashes
confirm suspect 1 is PersistentShadowClusterCulling and suspect 2 is
PersistentClusterCulling. Archived modules clamp all ten size reads.
R09 output remains unauthenticated. Blocked pending a concrete semantic
mismatch. No driver change, build or new device validation.

## NX01 closure — physical R09 dump, 2026-12-12

**Completed, driver unchanged.** Supersedes the outstanding capture request
in NX01.md. [Results](NX01-r09.jsonl) from the tester's POCO F5 files.
Both FNV hashes, entry points, fresh translations, workgroups 32×1×1,
override=1 wave=64 and five direct UMin(size,32) clamps each confirmed.
Both pass spirv-val --target-env vulkan1.3 (SPIRV-Tools v2022.4).
Only the unclamped-width hypothesis is closed for these binaries. Other
subgroup execution issues have lower priority pending specific evidence.

Archived GLSL450 modules used Device scope. R09 SPIR-V 1.6 declares
VulkanMemoryModel and uses QueueFamily. In pinned DXIL-SPIR-V
7ce4a2d2aae92fd4a078c10a59178bafa0668af0, dxil_converter.cpp
convert_entry_point defaults DXIL to Vulkan. opcodes/dxil/dxil_compute.cpp
selects QueueFamily under Vulkan and Device otherwise for global UAV
barriers with globally coherent UAV declarations. Workgroup execution
scope is unchanged. 0x948 combines AcquireRelease, UniformMemory,
WorkgroupMemory and ImageMemory. QueueFamily can cover workgroups of
one dispatch, without providing cross-family ordering or a grid rendezvous.
The exact settings of the older translator remain unknown.

Suspects 1/2 skipped 2690/2665 times. No gameplay in this capture.
The literal error name is absent, but numeric Vulkan loss and host memory
allocation failures are present. See [NX02](NX02.md). Neither a regression
nor dump causality is established. Do not repeat the global dump.

## NX02 — SSBO
[Static audit](NX02.md) with original EXP21 and R09 unchanged.
Both shaders index a 512-slot atomic queue with four control words via
set 2 binding 0 and a dynamic index at push offset 8. No demonstrated
descriptor truncation. No 64-bit SSBO operations. Runtime binding and
progress remain unresolved. Numeric device loss and host mapping failures
observed during bulk capture. No new binary or physical test.

## NX02v1 — targeted observation ready for device test
[VKD3D ab5d85269405b873ad0308c04549c8a77a8daf13](https://github.com/nandinho00/RE-VKD3D-A725/tree/ab5d85269405b873ad0308c04549c8a77a8daf13)
on R09. CPU-only metadata at ExecuteCommandLists and bounded queue
correlation. [Evidence review and limits](NX02.md#follow-up--selective-cpu-observation-nx02v1).
Host-tested, WCP built and download verified. Hardware pending. Only
suspect 2 released in the proposed run. No SSBO fix or driver change.

## NX02v1 — physical capture received
[Results](NX02.md#nx02v1--tester-capture-on-poco-f5-2026-12-12-1635).
26/26 sampled CPU bindings mapped the full queue. Cluster allowed, shadow
skipped. Full zero fills observed as commands. First timeline loss at
57436, responsible submission and relation to shutdown unresolved.

NX02v1 follow-up — reported transition freeze shifted to gameplay loading
with fullsync. Activation unverified, Android fallback seen in one log.
See NX02.md. No confirmed fix or change to the baseline.

## NX02 — EXP21 MR45752

[Port de três correções IR3 para a EXP21](MR45752/README.md). NX02v1 inalterado. Primeiro ensaio Shadow ignorado e Cluster permitido. Validação física pendente.

MR45752 com NX02v1, Cluster permitido e Shadow ignorado. Travamento pré-menu relatado, duas esperas -4, OOM explícito em um log Wine. [Análise](MR45752/README.md#resultado-físico-informado-em-12122026).

MR45752, controle 17h40. Ambos os skips confirmados, espera 68828 perdida e erro Scudo. [Resultados](MR45752/README.md).

17h59 — EXP21 original + NX02v1 recuperou gameplay com ambos os skips, geometria incompleta. Caminho por identificadores diferente da MR45752. [Detalhes](MR45752/README.md).

Série test1–test4 de 12/12. Identificadores nos quatro testes, perda de dispositivo em 1, 2 e 4. [Dados e limitações](MR45752/README.md).

MR45752 — jogador confirmou quatro execuções da mesma EXP21 MR45752 com NX02v1, sem mudança intencional. Isolamento das três alterações em andamento.

NX02 — [MR-A, MR-B e MR-C](MR45752/isolated/README.md) geradas a partir da árvore original da EXP21, verificadas e publicadas. Teste físico pendente, NX02v1 intacto. Mantida a observação anterior de fullsync em NX02.md, fora deste ensaio.

[EXP21 MR45752 NoForcedFlushall](MR45752/no-forced-flushall/README.md) — somente reversão de 0004 na MR completa. Mantido o suporte manual. Gameplay relatado pelo desenvolvedor em sua própria compilação. Validação física deste ZIP pendente.

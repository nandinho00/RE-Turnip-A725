# RE-ENGINE-EXTENDED — Phase 2

Independent investigation branch. Reference: [SteevenMX's R4-patched Turnip](https://github.com/StevenMXZ/Adreno-Tools-Drivers/releases/tag/v27.0.0-R4-patch), public binary ZIP SHA-256 `59e779c26558590b649e29322015ec073714589eecc4be0424b285d814011c32`; Mesa `dbfb907dbf0dcc32f49434c7d4d1ba81876ad280`, packaging tag commit `1d4a3f29eb404f4895e58356f4fe0ba7da61e768`. Keep the RE9 milestone and its driver untouched. No RETAIL PRAGMATA, MHS3 or other-game startup fix has been confirmed.

## First finding: the demo and the retail game use different names

[Capcom's Sketchbook support post](https://steamcommunity.com/app/3357650/discussions/0/686365984768972727/?l=english) identifies the demo as `PRAGMATA_SKETCHBOOK.exe`; the retail game uses `PRAGMATA.exe`. At the reference revisions:

- Turnip R4's built-in application rule checks the **Vulkan application name**, not a shader name. It accepts exactly `PRAGMATA.exe` ignoring case, not the Sketchbook executable. It also requires the Vulkan engine string `vkd3d` and the supported 32-bit-only SSBO atomic hardware class. If the program passes its original demo name, that rule does not opt in to the experimental AtomicUMax64/culling path.
- [VKD3D-Proton 91320c71](https://github.com/HansKristian-Work/vkd3d-proton/blob/91320c71a02fcd8852d427c73c8e7cd2351cdb14/libs/vkd3d/vkd3d_proton_app_workarounds.json) uses the **case-sensitive** executable prefix `PRAGMATA`; both official uppercase names qualify for strict byte-address wrapping and its per-entry culling rules. A renamed or lowercase executable may differ. Detected RE Engine has a separate culling fallback, not a guarantee of per-title strict wrapping.
- VKD3D's two culling rules match **demangled DXIL entry names** `PersistentClusterCulling` and `PersistentShadowClusterCulling`, applying wave clamp and fair scheduling. Turnip checks a different identity: Vulkan SPIR-V entry `main` plus complete-module size/FNV-1 on five shader variants, then checks three exact opcodes. A Vulkan entry `main` does not disprove a successful VKD3D per-entry match. We need the actual shaders to see whether any culling signatures or names changed.

`re-engine-extended/0001-enable-r4-profile-for-pragmata-sketchbook.patch` is a **demo-only A/B candidate**, not a tested launch fix. It adds one anchored alias for the officially named demo. It does not modify any locks, shaders, scheduling code, VKD3D rules or RE9 behavior. Apply after the original Android scripts, MR45752 bundle and R4 RE Engine patch, before compilation. Recipe: use the phase-1 binary provenance above and the original tagged `VARIANT=a7xx MESA_COMMIT=dbfb907dbf0dcc32f49434c7d4d1ba81876ad280` recipe; apply this patch to the prepared Mesa checkout. Do not use an unpinned Mesa head. The tested source matrix covers official name/case variants, other engines, similarly named non-demo executables, RE9 and MHS3.

## Capture before changing anything else

1. Identify **retail or Sketchbook** and run the known original R4 ZIP with the same clean upstream VKD3D and container settings. Do not apply legacy RE9 skips, fullsync, or forced shader/feature overrides. Preserve the current flushall choice; add only the `startup` debug token (`TU_DEBUG=startup` or append `,startup` to the existing value). Set `VKD3D_DEBUG=info` and `VKD3D_LOG_FILE=./pragmata-vkd3d.log` for one launch.
2. If ADB is available, before launching run:
   ```powershell
   adb logcat -T 1 -v threadtime "turnip:V" "Mesa:V" "vulkan:V" "GraphicsEnvironment:I" "AndroidRuntime:E" "*:S" > pragmata-startup.txt
   ```
   Stop with Ctrl+C on failure. Look for `drirc: tu_enable_re_engine_compat=true` (the config option only; device/engine/feature checks still apply), device creation and the first failing HRESULT/VkResult. No VKD3D log can mean the process never reached the DLL, not a culling failure. Keep logs private and remove unrelated data.
3. If device creation succeeded and the first failure occurs in shader/pipeline compilation, then capture shaders with `VKD3D_SHADER_DUMP_PATH` into an existing empty game-local directory. This is a **separate run**; the dump flag changes pipeline-library behavior. Do not confuse the dump run with the initial failure.
4. Run `python3 re-engine-extended/audit.py CAPTURE_DIRECTORY` locally with `spirv-dis` installed. Report the JSON, not proprietary shader modules. It lists stage, entrypoint, byte size, FNV-1, recognized 64-bit atomics, pointer storage class and the five R4 signature matches. Unsupported operations, global/other addressing forms, queue progress and synchronization remain separate questions. A call marked as a candidate is not proof the driver lowered or executed it.

## Verified and open

- Attachment compared byte-for-byte with the original release ZIP.
- Eight preserved RE9 visibility modules: seven compute + one fragment, one unused-return 64-bit SSBO UMax each; known RE9 culling module matches R4. A synthetic Vulkan shader with UMax and UMin was classified separately by the inspector; R4 covers the former under its conditions, not the latter.
- Retail name matches the R4 rule without this patch. Do not use the demo patch as an explanation for its startup failure. Whether the problem is DLL loading, feature negotiation, another AtomicInt64 opcode, culling or something else is **unresolved without a fresh failing launch**. MHS3 and other games will get independent traces, not the same presumed cause.

Local demo-only build passed NDK r29 (Android AArch64 API 35, Mesa SDK option 36); marked app regexes and the dynamic dependencies were checked at ELF level, and ZIP payload was verified. A/B candidate ZIP SHA-256 `b439b58aa4e15497da61ed10cdb9785e87719725ef0f03c648b3c443e42e974c`. No device test. Source-only changes and the audit are isolated on this branch; no old ref, release, or binary is replaced.

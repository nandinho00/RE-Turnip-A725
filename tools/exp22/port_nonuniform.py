#!/usr/bin/env python3
"""Prepare a selective QSA SPIR-V repair against the EXP22 source."""
from pathlib import Path
import difflib
import sys

path = Path(sys.argv[1]) / "src/freedreno/vulkan/tu_shader.cc"
source = path.read_text()
updated = source.replace('#include "vk_pipeline.h"\n',
                         '#include "vk_pipeline.h"\n#include "vk_shader_module.h"\n'
                         '#include <vector>\n')
anchor = 'nir_shader *\ntu_spirv_to_nir(struct tu_device *dev,'
assert updated.count(anchor) == 1 and updated != source
updated = updated.replace(anchor, '''// Restore the descriptor indexing decorations in the captured QSA module.
static bool
tu_repair_qsa_nonuniform(const uint32_t *words, size_t size,
                         std::vector<uint32_t> &fixed)
{
   if (!words || size != 15672)
      return false;
   uint64_t hash = UINT64_C(0xcbf29ce484222325);
   const auto *bytes = reinterpret_cast<const uint8_t *>(words);
   for (size_t i = 0; i < size; i++)
      hash = (hash * UINT64_C(0x100000001b3)) ^ bytes[i];
   if (hash != UINT64_C(0xa364b03f109a0ac2))
      return false;

   constexpr unsigned first = 0x574 / 4;
   for (unsigned i = 0; i < 14; i++) {
      const unsigned op = first + 3 * i;
      if (words[op] != 0x30047 || words[op + 2] != 21)
         return false;
   }
   fixed.assign(words, words + size / 4);
   for (unsigned i = 0; i < 14; i++)
      fixed[first + 3 * i + 2] = 5300;
   return true;
}

''' + anchor)
anchor = '   nir_shader *nir;\n   VkResult result =\n      vk_pipeline_shader_stage_to_nir'
assert updated.count(anchor) == 1
updated = updated.replace(anchor, '''   VkPipelineShaderStageCreateInfo repaired_stage{};
   VkShaderModuleCreateInfo repaired_module{};
   std::vector<uint32_t> fixed;
   if (stage == MESA_SHADER_COMPUTE &&
       static_cast<uint32_t>(dev->physical_device->dev_id.chip_id) == 0x07030002u) {
      const auto *module = vk_shader_module_from_handle(stage_info->module);
      const auto *inline_module =
         static_cast<const VkShaderModuleCreateInfo *>(stage_info->pNext);
      const bool inline_at_head = !module && inline_module &&
         inline_module->sType == VK_STRUCTURE_TYPE_SHADER_MODULE_CREATE_INFO;
      const uint32_t *words = nullptr;
      size_t size = 0;
      if (module && !module->nir) {
         words = reinterpret_cast<const uint32_t *>(module->data);
         size = module->size;
      } else if (inline_at_head) {
         words = inline_module->pCode;
         size = inline_module->codeSize;
      }
      if (tu_repair_qsa_nonuniform(words, size, fixed)) {
         repaired_module.sType = VK_STRUCTURE_TYPE_SHADER_MODULE_CREATE_INFO;
         repaired_module.pNext = inline_at_head ? inline_module->pNext : stage_info->pNext;
         repaired_module.codeSize = size;
         repaired_module.pCode = fixed.data();
         repaired_stage = *stage_info;
         repaired_stage.module = VK_NULL_HANDLE;
         repaired_stage.pNext = &repaired_module;
         stage_info = &repaired_stage;
      }
   }

''' + anchor)
name = "src/freedreno/vulkan/tu_shader.cc"
sys.stdout.writelines(difflib.unified_diff(source.splitlines(True),
                      updated.splitlines(True), "a/" + name, "b/" + name))

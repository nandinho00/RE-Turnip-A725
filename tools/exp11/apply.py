#!/usr/bin/env python3
"""Install the existing RE9 tracer in Turnip's native device dispatch table."""
import re
import sys
from pathlib import Path

tools = Path(__file__).resolve().parents[1]
mesa = Path(sys.argv[1]).resolve()
turnip = mesa / "src/freedreno/vulkan"
source = (tools / "re9-layer/layer.cpp").read_text()
first = source[:source.index("struct Instance")]
body = source[source.index("struct Target"):source.index("static PFN_vkVoidFunction device_hook")]
exclude = body.index("static Instance instance_for")
body = body[:exclude] + body[body.index("VKFN(VkResult, CreateShaderModule"):]

prefix = (Path(__file__).parent / "native.inc").read_text()
wrapper, install = prefix.split("// INSTALL\n")
body = body.replace("b->second.offset=off;", "b->second.offset=off; b->second.address=tu_buffer_from_handle(buffer)->vk.device_address;")
body = body.replace("    iovec dst{out, size}, src{const_cast<uint8_t *>(static_cast<const uint8_t *>(m->second.ptr)) + offset, size};\n    return process_vm_readv(getpid(), &dst, 1, &src, 1, 0) == static_cast<ssize_t>(size);",
    "    memcpy(out, static_cast<const uint8_t *>(m->second.ptr) + offset, size);\n    return true;")
body = body.replace('range=%" PRIu64 " address=', 'range=%" PRIu64 " buffer_size=%" PRIu64 " address=')
body = body.replace('source, stride, b, v.offset, v.size, v.address,', 'source, stride, b, v.offset, v.size, i == buffers.end() ? 0 : i->second.size, v.address,')
body = body.replace('std::array<uint8_t, 64>', 'std::array<uint8_t, 256>').replace(
    'std::array<uint8_t,64>', 'std::array<uint8_t,256>').replace('s>64', 's>256')
body = body.replace('uint32_t graphics_mask{}, compute_mask{};', '''uint32_t graphics_mask{}, compute_mask{};
    uint32_t graphics_stride{}, compute_stride{};
    unsigned first_event{};
    uint64_t heap_address{}, heap_size{};''')
body = body.replace('const char *op)\n{','const char *op)\n{',1)
start = body.index('        // Binding 0')
end = body.index('\n}\n', start)
body = body[:start] + '''        auto stride = compute ? c.compute_stride : c.graphics_stride;
        uint64_t address = stride && slot <= (UINT64_MAX-db)/stride ? db + stride*slot : 0;
        std::array<uint8_t, 256> bytes{};
        const auto descriptor_buffer = buffer_at(address);
        log("descriptor address=%" PRIx64 " buffer=%" PRIx64 " stride=%u",address,descriptor_buffer,stride);
        if (stride && stride <= bytes.size() && sample(descriptor_buffer,address,bytes.data(),stride)) {
            for (size_t length = 64; length <= stride; length += 64) {
                auto entry = descriptors.find(hash(bytes.data(),length));
                if (entry != descriptors.end() && !entry->second.ambiguous &&
                    entry->second.size == length && !memcmp(entry->second.data.data(),bytes.data(),length)) {
                    show_view(entry->second.view, "descriptor-buffer-bytes", stride);
                    return;
                }
            }
            View view{};
            if (decode_a7xx_ssbo(cb,bytes.data(),stride,&view)) {
                show_view(view,"descriptor-buffer-a7xx-roundtrip",stride);
                return;
            }
        }
        log("unresolved=descriptor-buffer-no-byte-match");
    } else if (c.heap_address) {
        log("unresolved=native-heap heap=%" PRIx64 " size=%" PRIu64,c.heap_address,c.heap_size);
    } else log("unresolved=no-descriptor");''' + body[end:]
# Use a descriptor's actual Turnip binding offset and stride. The common Vulkan
# implementations of the legacy APIs forward to these modern entry points.
begin = body.index('VKFN(void, CmdBindDescriptorSets,')
end = body.index('VKFN(void, CmdDispatch,', begin)
body = body[:begin] + wrapper[wrapper.index('VKFN(void, CmdBindDescriptorSets2,'):] + body[end:]
utility = (Path(__file__).parent / "descriptor.inc").read_text()
body = body.replace("static void work(", utility + "\nstatic void work(")
wrapper = wrapper[:wrapper.index('VKFN(void, CmdBindDescriptorSets2,')]
body = body.replace('device_proc<PFN_vk##name>(h, "vk" #name)', 'NATIVE(name,h)')
body = body.replace('if(r==VK_SUCCESS){LOCK;save(commands,key(c),Command{});}',
                    'if(r==VK_SUCCESS){LOCK; Command state{}; state.first_event=history_serial+1; save(commands,key(c),state);}')
body = body.replace("buffers.erase(key(b));", """buffers.erase(key(b));
      for (auto &handle : watched) if (handle == key(b)) handle = 0;""")
body = body.replace('uint64_t slot = uint64_t(', 'uint64_t slot = uint32_t(')
body = body.replace(')[t.word]) + t.bias;', ')[t.word] + t.bias);')
body = body.replace("    c.matched = true;", """    if (!c.matched) {
        unsigned first = history_serial >= history.size() ? history_serial-history.size()+1 : 1;
        for (unsigned serial = std::max(first,c.first_event); serial <= history_serial; ++serial) {
            const auto &item=history[serial % history.size()];
            if (item.serial == serial && item.cmd == key(cb) && !item.a && !item.b)
                emit(item);
        }
    }
    c.matched = true;""")
a = body.index("    auto cmd=commands.find(key(c));", body.index("static void barriers("))
b = body.index("\n}", a)
body = body[:a] + """    auto cmd=commands.find(key(c));
    for (uint32_t j=0; j<i->memoryBarrierCount; ++j) {
        const auto &barrier=i->pMemoryBarriers[j];
        event("global-barrier-stages",key(c),0,0,barrier.srcStageMask,barrier.dstStageMask,0);
        event("global-barrier-access",key(c),0,0,barrier.srcAccessMask,barrier.dstAccessMask,0);
        if (cmd != commands.end() && cmd->second.matched) {
            emit(history[(history_serial - 1) % history.size()]);
            emit(history[history_serial % history.size()]);
        }
    }""" + body[b:]
start = body.index('static void submission(')
end = body.index('VKFN(void, CmdUpdateBuffer,',start)
body = body[:start] + install.split("// SUBMIT\n",1)[1] + body[end:]
install = install.split("// SUBMIT\n",1)[0]
names = re.findall(r'^VKFN\(\w+,\s*(\w+),',body,re.M)
names += re.findall(r'^(?:BIND2|BDA|MAP2|UNMAP2|DRAW_INDIRECT|DRAW_COUNT|COPY2|BARRIER2|SUBMIT2)\((\w+)\)',body,re.M)
skip = {"CmdDispatch","CmdCopyBuffer","CmdPipelineBarrier","QueueSubmit"}
selected = []
for name in names:
    if name in skip or (name.endswith("KHR") and name[:-3] in names):
        continue
    selected.append(f"    HOOK({name}, {name});")
# Keep unused layer aliases out of warnings emitted by Mesa builds.
body = body.replace('static VKAPI_ATTR ret', '[[maybe_unused]] static VKAPI_ATTR ret')
first = first.replace('#include <vulkan/vk_layer.h>', '#include "tu_device.h"\n#include "tu_buffer.h"\n#include "tu_cmd_buffer.h"\n#include "freedreno_dev_info.h"\n#include "tu_descriptor_set.h"\n#include "vk_command_buffer.h"\n#include "vk_queue.h"')
first = first.replace('#define EXPORT extern "C" __attribute__((visibility("default")))\n','')
first = first.replace('static constexpr char layer_name[] = "VK_LAYER_RE9_visibility";\n','')
first = first.replace('RE9VIS', 'RE9EXP11')
(turnip / "tu_re9_visibility.cc").write_text(first + wrapper + body.replace('#include "targets.h"', '#include "tu_re9_targets.h"') + install.replace("@HOOKS@", "\n".join(selected)))
(turnip / "tu_re9_targets.h").write_bytes((tools / "re9-layer/targets.h").read_bytes())
for file, old, new in (
    ("meson.build", "  'tu_device.cc',", "  'tu_device.cc',\n  'tu_re9_visibility.cc',"),
    ("tu_device.cc", "   *pDevice = tu_device_to_handle(device);",
     "   tu_re9_visibility_install(device);\n   *pDevice = tu_device_to_handle(device);"),
    ("tu_device.h", "struct tu_device_memory\n{",
     "void tu_re9_visibility_install(struct tu_device *device);\n"
     "void tu_re9_visibility_fill(VkCommandBuffer, VkDeviceAddress, VkDeviceSize, uint32_t);\n\nstruct tu_device_memory\n{"),
    ("tu_clear_blit.cc",
     "   TU_CALLX(cmd->device, tu_cmd_fill_buffer)(commandBuffer, dstAddr, fillSize,",
     "   tu_re9_visibility_fill(commandBuffer, dstAddr, fillSize, data);\n"
     "   TU_CALLX(cmd->device, tu_cmd_fill_buffer)(commandBuffer, dstAddr, fillSize,"),
):
    path = turnip / file
    content = path.read_text()
    if file == "tu_device.h" and new not in content:
        content = content.replace("void tu_re9_visibility_install(struct tu_device *device);\n\n", "")
    if new not in content:
        assert content.count(old) == 1, file
        path.write_text(content.replace(old,new))

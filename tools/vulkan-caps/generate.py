"""Generate a Vulkan capability report for the Winlator Vulkan entry points."""
import sys
import xml.etree.ElementTree as ET

registry = ET.parse(sys.argv[1])
structs = {t.get("name"): t for t in registry.findall("./types/type") if t.get("category") == "struct"}

def dump(name, value, prefix=None):
    prefix = prefix or value
    for member in structs[name].findall("member"):
        field, typ = member.findtext("name"), member.findtext("type")
        if field in {"sType", "pNext"}:
            continue
        expr = f"{value}.{field}"
        if typ in structs:
            dump(typ, expr, prefix + "." + field)
            continue
        label = prefix + "." + field
        tail = member.find("name").tail or ""
        array = tail.strip().startswith("[")
        if array and typ == "char":
            print(f'    fprintf(out, "{label}=%s\\n", {expr});')
            continue
        if array:
            print(f'    for (size_t i=0; i<sizeof({expr})/sizeof({expr}[0]); i++) {{')
            label += "[%zu]"
            expr += "[i]"
        fmt, cast = ("%g", "(double)") if typ == "float" else ("%llu", "(unsigned long long)")
        if typ in {"int32_t", "int64_t"}:
            fmt, cast = "%lld", "(long long)"
        print(f'    fprintf(out, "{label}={fmt}\\n", {"i, " if array else ""}{cast}{expr});')
        if array:
            print("    }")

def chain(root, query, nodes):
    print(f"    {root} core = {{ .sType = {structs[root].find('member').get('values')} }};")
    for i, (name, condition) in enumerate(nodes):
        stype = structs[name].find("member").get("values")
        print(f"    {name} n{i} = {{ .sType = {stype} }};")
        print(f"    if ({condition}) {{ n{i}.pNext = core.pNext; core.pNext = &n{i}; }}")
    print(f"    {query}(device, &core);")
    dump(root, "core")
    for i, (name, condition) in enumerate(nodes):
        print(f"    if ({condition}) {{")
        dump(name, f"n{i}", name)
        print("    }")

for category, root, query in (
    ("Features", "VkPhysicalDeviceFeatures2", "features2"),
    ("Properties", "VkPhysicalDeviceProperties2", "properties2"),
):
    nodes = [(f"VkPhysicalDeviceVulkan1{v}{category}", f"api >= VK_API_VERSION_1_{max(v, 2)}") for v in (1,2,3,4)]
    for suffix, ext in (
        ("DescriptorBufferEXT", "VK_EXT_descriptor_buffer"),
        ("DescriptorHeapEXT", "VK_EXT_descriptor_heap"),
        ("MeshShaderEXT", "VK_EXT_mesh_shader"),
        ("FragmentShaderBarycentricKHR", "VK_KHR_fragment_shader_barycentric"),
        ("ShaderMaximalReconvergenceKHR", "VK_KHR_shader_maximal_reconvergence"),
        ("ShaderQuadControlKHR", "VK_KHR_shader_quad_control"),
        ("ShaderImageAtomicInt64EXT", "VK_EXT_shader_image_atomic_int64"),
    ):
        name = "VkPhysicalDevice" + suffix.removesuffix(ext.split("_")[1]) + category + ext.split("_")[1]
        if name in structs:
            nodes.append((name, f'has_ext(exts, count, "{ext}")'))
    print(f'    fprintf(out,"[{category}]\\n");\n    {{')
    chain(root, query, nodes)
    print("    }")

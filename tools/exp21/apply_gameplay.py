#!/usr/bin/env python3
"""Keep the optional EXP20 instrumentation off the default gameplay path."""
from pathlib import Path
import sys

root = Path(sys.argv[1]) / "src/freedreno/vulkan"
path = root / "tu_re9_visibility.cc"
source = path.read_text()
if 'log("EXP20 ACTIVE' not in source or "re9_gameplay_trace_enabled()" in source:
    sys.exit("Expected an EXP20 Mesa tree without the gameplay patch")

def insert(signature, body):
    global source
    start = source.index(signature)
    start = source.index("\n{\n", start) + 3
    source = source[:start] + body + source[start:]

anchor = "unsigned tu_re9_repair_mode()"
offset = source.index("struct Buffer {")
source = source[:offset] + '''// Diagnostic copies and shader inspection are opt-in in the gameplay build.
static bool re9_gameplay_trace_enabled()
{
    static const bool enabled=[] {
#ifdef __ANDROID__
        char value[PROP_VALUE_MAX]{};
        __system_property_get("debug.re9vis.trace",value);
        return !strcmp(value,"1");
#else
        return false;
#endif
    }();
    return enabled;
}

''' + source[offset:]
for function in ("void tu_re9_readback_submit(", "void tu_re9_poll_indirect(",
                 "void tu_re9_visibility_fill("):
    insert(function, "    if (!re9_gameplay_trace_enabled()) return;\n")
insert(anchor, "    if (!re9_gameplay_trace_enabled()) return 0;\n")
insert("unsigned tu_re9_audit_input(", "    if (!re9_gameplay_trace_enabled()) return 0;\n")
insert("void tu_re9_visibility_install(", '''    if (!re9_gameplay_trace_enabled()) {
        log("EXP21 GAMEPLAY ACTIVE gpu=%s trace=off",device->physical_device->name);
        return;
    }
''')
path.write_text(source)

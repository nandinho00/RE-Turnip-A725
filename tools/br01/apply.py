from pathlib import Path
import re
p=Path("src/freedreno/vulkan/tu_shader.cc")
s=p.read_text()
# Instrument the actual lowering call, without changing descriptor ABI.
pattern=r"(?m)^([ \t]*)(NIR_PASS(?:_V)?\([^\n]*\bnir_lower_ssbo\b[^;]*;)"
matches=list(re.finditer(pattern,s))
if len(matches)!=1:
    raise SystemExit("BR01: expected one SSBO lowering call, found "+str(len(matches)))
m=matches[0]
s=s[:m.start()]+m.group(1)+'fprintf(stderr, "BR01: SSBO lowering invoked\\n");\n'+m.group(0)+s[m.end():]
p.write_text(s)
print("BR01: instrumented SSBO lowering")

from pathlib import Path
import sys
p=Path(sys.argv[1])/"src/freedreno/vulkan/tu_device.cc"
s=p.read_text()
a="   p->minSubgroupSize = tu_min_subgroup_size(pdevice);"
assert s.count(a)==1, "Half-wave patch missing"
s=s.replace(a,a+'''
   fprintf(stderr, "BR04.1 subgroup: base=%u fiber=%u min=%u max=%u\\n",
           (unsigned)pdevice->info->threadsize_base,
           (unsigned)pdevice->info->props.has_getfiberid,
           (unsigned)p->minSubgroupSize,
           (unsigned)tu_subgroup_size(pdevice));''')
p.write_text(s)

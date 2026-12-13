#!/usr/bin/env python3
"""Compare production prefetch routing on the recovered EXP21 and PF01 trees."""
from pathlib import Path
import re, subprocess, sys, tempfile
old, new = map(Path,sys.argv[1:])
def source(root,which):
    return (root / ('src/freedreno/'+which)).read_text()
def condition(root):
    s=source(root,'ir3/ir3_nir.c')
    rx=r'   if \((.*?)\)\n      progress \|= OPT\(s, ir3_nir_opt_prefetch_descriptors, so\);'
    # Only multiline conditional immediately preceding the named pass.
    i=s.index('      progress |= OPT(s, ir3_nir_opt_prefetch_descriptors, so);')
    j=s.rfind('   if (',0,i)
    return re.fullmatch(rx,s[j:i+len('      progress |= OPT(s, ir3_nir_opt_prefetch_descriptors, so);')],re.S)[1]
props=source(new,'common/freedreno_devices.py')
assert props.count('non_fs_descriptor_prefetch_quirk = True,')==1
assert re.search(r'a7xx_gen1 = GPUProps\(\s*non_fs_descriptor_prefetch_quirk = True,',props)
for alias in ('FD725','FD740'):
    i=props.index('name="'+alias+'"')
    gen=re.search(r'a7xx_gen[12]',props[i:i+750])[0]
    assert gen==('a7xx_gen1' if alias=='FD725' else 'a7xx_gen2'), (alias,gen)
pre = '''
#include <stdio.h>
#include <assert.h>
enum { MESA_SHADER_VERTEX, MESA_SHADER_FRAGMENT, MESA_SHADER_COMPUTE };
enum { IR3_DBG_NOPREAMBLE=1, IR3_DBG_NODESCPREFETCH=2 };
static int ir3_shader_debug;
'''
fun = '''
static int %s(int gen, int q, int stage) {
   struct { struct { int non_fs_descriptor_prefetch_quirk; } props; } info = {{q}};
   struct { void *opaque; int gen; } simple;
   (void) simple;
   struct { __typeof__(info) *info; int gen; } compiler = {&info,gen};
   struct { __typeof__(compiler) *compiler; } storage = {&compiler}, *so = &storage;
   struct { struct { int stage; } info; } shader = {{stage}}, *s = &shader;
   (void) s;
   return (%s);
}
'''
post = r'''
int main(void) {
 int n=0, changed=0;
 for (int g=6;g<=8;g++) for (int quirk=0;quirk<=1;quirk++)
  for (int stage=0;stage<3;stage++) for (ir3_shader_debug=0;ir3_shader_debug<4;ir3_shader_debug++) {
   int a=old(g,quirk,stage), b=fix(g,quirk,stage);
   int expected = a && !(quirk && stage != MESA_SHADER_FRAGMENT);
   assert(b==expected);
   n++; changed+=a!=b;
  }
 ir3_shader_debug=0;
 assert(old(7,1,MESA_SHADER_VERTEX) && !fix(7,1,MESA_SHADER_VERTEX) && fix(7,1,MESA_SHADER_FRAGMENT));
 printf("%d render-stage/ASIC/debug cases passed; %d targeted differences, all others unchanged.\n",n,changed);
}
'''
with tempfile.TemporaryDirectory() as d:
    p=Path(d)
    (p/'test.c').write_text(pre+(fun%('old',condition(old)))+(fun%('fix',condition(new)))+post)
    subprocess.run(['cc','-std=gnu11','-Wall','-Wextra','-Werror',str(p/'test.c'),'-o',str(p/'test')],check=True)
    subprocess.run([str(p/'test')],check=True)

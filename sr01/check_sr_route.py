#!/usr/bin/env python3
"""Run old and minimally patched EndCommandBuffer branch, mocking stream emission only.
This establishes the branch routing, not GPU/hardware failure.
"""
import pathlib, subprocess, tempfile, sys
tree=pathlib.Path(sys.argv[1])
diff=pathlib.Path(__file__).with_name('8a494f248a708673dad59b149132a700d07f8eb1.patch')
source=(tree/'src/freedreno/vulkan/tu_cmd_buffer.cc').read_text()
i=source.index('tu_EndCommandBuffer(VkCommandBuffer commandBuffer)')
b=source.index('   if (cmd_buffer->state.pass)', i)
e=source.index('   if (cmd_buffer->vk.level',b)
old=source[b:e]
patch=diff.read_text().splitlines()
removed=[]
added=[]
inside=False
for line in patch:
    if line.startswith('@@'):
        inside=True
        continue
    if inside and line=='-- ':
        break
    if inside:
        if line[0] in ' -': removed.append(line[1:])
        if line[0] in ' +': added.append(line[1:])
assert removed and added
orig='\n'.join(removed)
new='\n'.join(added)
# The hunk ends just before the clean/flush body preserved in old.
# Include the signature line initially matched only by hunk header.
assert old.count(orig)==1,(old,orig)
patched=old.replace(orig,new)
pre='''#include <cassert>
#include <cstdio>
enum { CHIP, SR_NONE, SR_IN_CHAIN, SR_IN_CHAIN_AFTER_PRE_CHAIN, SR_IN_PRE_CHAIN };
enum { TU_CMD_FLAG_CCU_CLEAN_COLOR=1, TU_CMD_FLAG_CCU_CLEAN_DEPTH=2, UCHE_CLEAN=4, WAIT_IDLE=8 };
struct Cache { int flush_bits=0, pending_flush_bits=0; };
struct Cmd { struct State { bool pass; int suspend_resume; Cache cache, renderpass_cache; } state;
             int primary_seen=0, renderpass_seen=0; };
static void tu_clean_all_pending(Cache *cache) { cache->flush_bits|=cache->pending_flush_bits&UCHE_CLEAN; }
template<int chip> static void tu_emit_cache_flush(Cmd *cmd) { cmd->primary_seen|=cmd->state.cache.flush_bits; }
template<int chip> static void tu_emit_cache_flush_renderpass(Cmd *cmd) { cmd->renderpass_seen|=cmd->state.renderpass_cache.flush_bits; }
'''
post=r'''int main() {
 for (int state : (int []){SR_NONE, SR_IN_CHAIN, SR_IN_CHAIN_AFTER_PRE_CHAIN, SR_IN_PRE_CHAIN}) {
  for (bool pass : (bool[]){false,true}) {
   for (bool deferred : (bool[]){false,true}) {
    Cmd a{{pass,state,{deferred?WAIT_IDLE:UCHE_CLEAN|WAIT_IDLE,deferred?UCHE_CLEAN:0},{0,0}}}, b=a;
   old_end(&a); patched_end(&b);
   bool expected = !pass || state==SR_IN_CHAIN || state==SR_IN_CHAIN_AFTER_PRE_CHAIN;
   assert(((b.primary_seen&(UCHE_CLEAN|WAIT_IDLE))==(UCHE_CLEAN|WAIT_IDLE))==expected);
   assert(((a.primary_seen&(UCHE_CLEAN|WAIT_IDLE))==(UCHE_CLEAN|WAIT_IDLE))==!pass);
   assert(a.renderpass_seen==b.renderpass_seen);
   if (pass && expected) printf("case %d with retained renderpass (%s clean): pre-chain clean+wait lost on old, emitted on original cs with patch\n",state,deferred?"pending":"active");
   }
  }
 }
}
'''
with tempfile.TemporaryDirectory(dir=diff.parent) as p:
  p=pathlib.Path(p)
  f=p/'test.cpp'
  f.write_text(pre+'void old_end(Cmd *cmd_buffer){\n'+old+'}\n'
               +'void patched_end(Cmd *cmd_buffer){\n'+patched+'}\n'+post)
  subprocess.run(['g++','-std=gnu++17','-Wall','-Wextra','-Werror',str(f),'-o',str(p/'run')],check=True)
  subprocess.run([str(p/'run')],check=True)

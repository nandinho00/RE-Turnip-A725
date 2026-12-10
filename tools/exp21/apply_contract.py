#!/usr/bin/env python3
"""Apply the submit-correlated visibility capture to an EXP20 Mesa tree."""
from pathlib import Path
import sys

path = Path(sys.argv[1]) / "src/freedreno/vulkan/tu_re9_visibility.cc"
source = path.read_text()
if "static bool contract_enabled()" in source:
    sys.exit("Capture already applied")
if "EXP20 ACTIVE" not in source:
    sys.exit("Apply EXP20 before the contract capture")

def replace(old, new):
    global source
    if source.count(old) != 1:
        raise RuntimeError(f"Expected exactly one anchor {old}")
    source = source.replace(old, new)

start = source.index("struct Region {")
end = source.index("static std::array<Region,32>", start)
region = source[start:end]
source = source[:start] + source[end:]
impl = Path(__file__).with_name("contract.inc").read_text()
begin = impl.index("struct ContractEvent {")
end = impl.index("static uint64_t contract_generation", begin)
replace("struct Command {", region + impl[begin:end] + """struct Command {
    std::vector<uint64_t> contract;
    uint64_t contract_generation{};
    bool contract_overflow{};""")
replace("struct Writer {", impl[:begin] + impl[end:] + "\nstruct Writer {")
replace("    report_event(record,nullptr);", """    report_event(record,nullptr);
    if (contract_enabled()) {
        auto cmd=commands.find(e.cmd);
        if (cmd!=commands.end())
            contract_add(cmd->second,{record.source,record.destination,record.order,0,
                e.src_stages,e.dst_stages,e.src_access,e.dst_access,e.op});
    }""")
replace("    for (uint32_t i=0;i<submit->command_buffer_count;i++) {",
        """    const uint64_t submission=contract_enabled() ? ++contract_submission : 0;
    for (uint32_t i=0;i<submit->command_buffer_count;i++) {""")
replace("        static unsigned correlated;", """        contract_submit(command,state->first,queue->msm_queue_id,queue->fence,submission,i);
        static unsigned correlated;""")
replace("    if(r==VK_SUCCESS){LOCK; Command state{}; state.first_event=history_serial+1; save(commands,key(c),state);}",
        """    if(r==VK_SUCCESS){
        LOCK;
        Command state{};
        state.first_event=history_serial+1;
        if (contract_enabled()) state.contract_generation=++contract_generation;
        save(commands,key(c),std::move(state));
    }""")
replace("            log(\"producer-uav-binding", """            contract_add(c,{{},r,++trace_order,t.hash,0,0,0,0,"compute-uav"});
            log("producer-uav-binding""")
replace("        if (reader) {", """        if (contract_enabled())
            contract_add(c,{reader ? r : Region{},reader ? Region{} : r,
                ++trace_order,t.hash,0,0,0,0,reader ? "viscopy" :
                (compute ? "compute-writer" : "graphics-writer"),tu_cmd_buffer_from_handle(cb)->state.pass!=nullptr});
        if (reader) {""")
replace("        s.last_global=++trace_order;", """        s.last_global=++trace_order;
        contract_add(s,{{},{},s.last_global,0,b.srcStageMask,b.dstStageMask,
            b.srcAccessMask,b.dstAccessMask,"global"});""")
replace("    log(\"EXP20 ACTIVE", """    if (contract_enabled())
        __android_log_print(ANDROID_LOG_INFO,"RE9CONTRACT","capture=active umax=off pid=%d",getpid());
    log("EXP20 ACTIVE""")
replace("    HOOK(CmdDispatchBase, CmdDispatchBase);", """    HOOK(CmdDispatchBase, CmdDispatchBase);
    if (contract_enabled()) HOOK(CmdDispatch, CmdDispatch);""")
path.write_text(source)

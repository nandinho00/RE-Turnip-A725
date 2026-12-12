#!/usr/bin/env python3
"""Create the RE9 append-stage variant for a host that binds scratch set 3."""
import argparse
import subprocess
from pathlib import Path

parser = argparse.ArgumentParser(description=__doc__)
parser.add_argument("original", type=Path)
parser.add_argument("output", type=Path)
parser.add_argument("spirv_tools", type=Path)
parser.add_argument("--shared-range", action="store_true",
                    help="map a producer view into canonical scratch cells through binding 2")
args = parser.parse_args()
original, output, spirv_tools = args.original, args.output, args.spirv_tools
data = original.read_bytes()
digest = 0xCBF29CE484222325
for byte in data:
    digest = ((digest * 0x100000001B3) & 0xFFFFFFFFFFFFFFFF) ^ byte
# Original capture variants and the one QSA compute variant recovered in EXP14.
variants = {
    0xA364B03F109A0AC2: ("%657", "%650", "%633", True, False),
    0xE7842279293A57FF: ("%657", "%650", "%633", False, False),
    0x67B48B82B2BCC979: ("%659", None, None, False, False),
    0x4BC56A3EFD2FC7D5: ("%659", None, None, False, False),
    0xE1BE824F47E6992B: ("%84", "%75", "%53", False, True),
}
if digest not in variants:
    raise SystemExit("Expected an exact captured visibility producer")
result, cell, value, qsa, fragment = variants[digest]
source = subprocess.check_output([spirv_tools / "spirv-dis", original], text=True)

def replace(old, new):
    global source
    if source.count(old) != 1:
        raise ValueError(f"Unexpected SPIR-V structure: {old}")
    source = source.replace(old, new)

source = "\n".join(line for line in source.splitlines() if
                   "OpCapability Int64Atomics" not in line and line.strip() != "OpNop")
if qsa:
    if source.count(" Volatile") != 14:
        raise SystemExit("Unexpected QSA decorations")
    source = source.replace(" Volatile", " NonUniform")
else:
    atomic = next(line for line in source.splitlines() if f"{result} = OpAtomicUMax " in line)
    operands = atomic.split()
    pointer, detected_value = operands[4], operands[-1]
    address = next(line for line in source.splitlines() if f"{pointer} = OpAccessChain " in line)
    detected_cell = address.split()[-1]
    if (cell and detected_cell != cell) or (value and detected_value != value):
        raise SystemExit("Unexpected original visibility operands")
    cell, value = detected_cell, detected_value
replace("       %void = OpTypeVoid", """               OpDecorate %re9_words ArrayStride 4
               OpMemberDecorate %re9_scratch_type 0 Offset 0
               OpDecorate %re9_scratch_type Block
               OpDecorate %re9_scratch DescriptorSet 3
               OpDecorate %re9_scratch Binding 0
       %void = OpTypeVoid""")
main_line = next(line for line in source.splitlines() if "%main = OpFunction " in line)
extra_types = ""
if "OpTypeBool" not in source:
    extra_types += "%bool = OpTypeBool\n"
if "OpTypePointer StorageBuffer %uint" not in source:
    extra_types += "%_ptr_StorageBuffer_uint = OpTypePointer StorageBuffer %uint\n"
extra_types += ("%re9_u32_bits = OpConstant %uint 32\n"
                "%re9_false = OpConstantFalse %bool\n"
                "%re9_true = OpConstantTrue %bool\n")
if fragment:
    entry = next(line for line in source.splitlines() if 'OpEntryPoint Fragment' in line)
    replace(entry, entry + " %re9_helper")
    replace("               OpDecorate %re9_words ArrayStride 4",
            "               OpDecorate %re9_helper BuiltIn HelperInvocation\n"
            "               OpDecorate %re9_words ArrayStride 4")
    extra_types += ("%re9_helper_ptr = OpTypePointer Input %bool\n"
                    "%re9_helper = OpVariable %re9_helper_ptr Input\n")
replace(main_line, extra_types + """  %re9_words = OpTypeRuntimeArray %uint
%re9_scratch_type = OpTypeStruct %re9_words
%re9_scratch_ptr = OpTypePointer StorageBuffer %re9_scratch_type
%re9_scratch = OpVariable %re9_scratch_ptr StorageBuffer
%re9_append_type = OpTypeFunction %void %uint %ulong
""" + main_line)
if qsa:
    atomic = f"{result} = OpAtomicLoad %ulong %656 %uint_1 %uint_0"
else:
    atomic = atomic.strip()
replace(atomic, f"{result} = OpFunctionCall %void %re9_append {cell} {value}")

# Scratch DWORDs: allocation counter, overflow flag, cell count, capacity,
# heads[cell_count], then nodes[capacity] as {low, high, previous}.
source += """
%re9_append = OpFunction %void None %re9_append_type
%re9_cell = OpFunctionParameter %uint
%re9_value = OpFunctionParameter %ulong
%re9_entry = OpLabel
%re9_count_ptr = OpAccessChain %_ptr_StorageBuffer_uint %re9_scratch %uint_0 %uint_2
%re9_count = OpLoad %uint %re9_count_ptr
%re9_in_range = OpULessThan %bool %re9_cell %re9_count
OpSelectionMerge %re9_exit None
OpBranchConditional %re9_in_range %re9_reserve %re9_invalid
%re9_invalid = OpLabel
%re9_invalid_ptr = OpAccessChain %_ptr_StorageBuffer_uint %re9_scratch %uint_0 %uint_1
%re9_invalid_old = OpAtomicOr %uint %re9_invalid_ptr %uint_1 %uint_0 %uint_1
OpBranch %re9_exit
%re9_reserve = OpLabel
%re9_alloc = OpAccessChain %_ptr_StorageBuffer_uint %re9_scratch %uint_0 %uint_0
%re9_cap_ptr = OpAccessChain %_ptr_StorageBuffer_uint %re9_scratch %uint_0 %uint_3
%re9_cap = OpLoad %uint %re9_cap_ptr
%re9_initial = OpAtomicLoad %uint %re9_alloc %uint_1 %uint_0
OpBranch %re9_reserve_loop
%re9_reserve_loop = OpLabel
%re9_node = OpPhi %uint %re9_initial %re9_reserve %re9_previous_count %re9_retry
%re9_has_space = OpULessThan %bool %re9_node %re9_cap
OpLoopMerge %re9_reservation_result %re9_retry None
OpBranchConditional %re9_has_space %re9_cas %re9_reservation_result
%re9_cas = OpLabel
%re9_next_count = OpIAdd %uint %re9_node %uint_1
%re9_previous_count = OpAtomicCompareExchange %uint %re9_alloc %uint_1 %uint_0 %uint_0 %re9_next_count %re9_node
%re9_claimed = OpIEqual %bool %re9_previous_count %re9_node
OpBranchConditional %re9_claimed %re9_reservation_result %re9_retry
%re9_retry = OpLabel
OpBranch %re9_reserve_loop
%re9_reservation_result = OpLabel
%re9_success = OpPhi %bool %re9_false %re9_reserve_loop %re9_true %re9_cas
OpSelectionMerge %re9_done None
OpBranchConditional %re9_success %re9_publish %re9_overflow
%re9_publish = OpLabel
%re9_head_index = OpIAdd %uint %re9_cell %uint_4
%re9_head = OpAccessChain %_ptr_StorageBuffer_uint %re9_scratch %uint_0 %re9_head_index
%re9_previous = OpAtomicExchange %uint %re9_head %uint_1 %uint_0 %re9_node
%re9_node_start = OpIAdd %uint %re9_count %uint_4
%re9_node_delta = OpIMul %uint %re9_node %uint_3
%re9_index = OpIAdd %uint %re9_node_start %re9_node_delta
%re9_index_hi = OpIAdd %uint %re9_index %uint_1
%re9_index_next = OpIAdd %uint %re9_index %uint_2
%re9_dst_lo = OpAccessChain %_ptr_StorageBuffer_uint %re9_scratch %uint_0 %re9_index
%re9_dst_hi = OpAccessChain %_ptr_StorageBuffer_uint %re9_scratch %uint_0 %re9_index_hi
%re9_dst_next = OpAccessChain %_ptr_StorageBuffer_uint %re9_scratch %uint_0 %re9_index_next
%re9_lo = OpUConvert %uint %re9_value
%re9_shifted = OpShiftRightLogical %ulong %re9_value %re9_u32_bits
%re9_hi = OpUConvert %uint %re9_shifted
OpStore %re9_dst_lo %re9_lo
OpStore %re9_dst_hi %re9_hi
OpStore %re9_dst_next %re9_previous
OpBranch %re9_done
%re9_overflow = OpLabel
%re9_flag_ptr = OpAccessChain %_ptr_StorageBuffer_uint %re9_scratch %uint_0 %uint_1
%re9_flag_old = OpAtomicOr %uint %re9_flag_ptr %uint_1 %uint_0 %uint_1
OpBranch %re9_done
%re9_done = OpLabel
OpBranch %re9_exit
%re9_exit = OpLabel
OpReturn
OpFunctionEnd
"""
if fragment:
    replace("%re9_entry = OpLabel", """%re9_entry = OpLabel
%re9_helper_value = OpLoad %bool %re9_helper
OpSelectionMerge %re9_real_invocation None
OpBranchConditional %re9_helper_value %re9_exit_helper %re9_real_invocation
%re9_exit_helper = OpLabel
OpReturn
%re9_real_invocation = OpLabel""")
if args.shared_range:
    # Binding 2 stores {first_cell, cells_in_view}. Every producer in
    # the same visibility epoch shares binding 0, but has its own view.
    replace("               OpDecorate %re9_scratch Binding 0",
            """               OpDecorate %re9_scratch Binding 0
               OpDecorate %re9_view DescriptorSet 3
               OpDecorate %re9_view Binding 2
               OpDecorate %re9_view NonWritable""")
    replace("%re9_scratch = OpVariable %re9_scratch_ptr StorageBuffer",
            """%re9_scratch = OpVariable %re9_scratch_ptr StorageBuffer
%re9_view = OpVariable %re9_scratch_ptr StorageBuffer""")
    replace("%re9_in_range = OpULessThan %bool %re9_cell %re9_count",
            """%re9_bias_ptr = OpAccessChain %_ptr_StorageBuffer_uint %re9_view %uint_0 %uint_0
%re9_view_size_ptr = OpAccessChain %_ptr_StorageBuffer_uint %re9_view %uint_0 %uint_1
%re9_bias = OpLoad %uint %re9_bias_ptr
%re9_view_size = OpLoad %uint %re9_view_size_ptr
%re9_canonical_cell = OpIAdd %uint %re9_bias %re9_cell
%re9_local_range = OpULessThan %bool %re9_cell %re9_view_size
%re9_no_wrap = OpUGreaterThanEqual %bool %re9_canonical_cell %re9_bias
%re9_global_range = OpULessThan %bool %re9_canonical_cell %re9_count
%re9_local_valid = OpLogicalAnd %bool %re9_local_range %re9_no_wrap
%re9_in_range = OpLogicalAnd %bool %re9_local_valid %re9_global_range""")
    replace("%re9_head_index = OpIAdd %uint %re9_cell %uint_4",
            "%re9_head_index = OpIAdd %uint %re9_canonical_cell %uint_4")
asm = output.with_suffix(".spvasm")
asm.write_text(source)
subprocess.run([spirv_tools / "spirv-as", "--target-env", "spv1.3", asm, "-o", output], check=True)
subprocess.run([spirv_tools / "spirv-val", "--target-env", "vulkan1.3", output], check=True)

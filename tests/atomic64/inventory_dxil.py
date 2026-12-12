#!/usr/bin/env python3
"""Inventory Atomic64 instructions in captured DXIL containers via DXC."""

import argparse
import hashlib
import json
import re
import subprocess
from pathlib import Path


NAMES = ["add", "and", "or", "xor", "imin", "imax", "umin", "umax", "exchange"]
ATOMICS = re.compile(
    r"(?:(%[-\w.$]+)\s*=\s*)?(?:tail\s+)?call\s+i64\s+"
    r"@dx\.op\.(atomicBinOp|atomicCompareExchange)\.i64\(([^\n]*)\)"
)
MEMORY_ATOMICS = re.compile(
    r"(%[-\w.$]+)\s*=\s*(atomicrmw|cmpxchg)\s+(?:weak\s+)?"
    r"(?:volatile\s+)?(?:(\w+)\s+)?i64\s+(?:addrspace\((\d+)\)\s*)?\*"
)


def referenced(result, function):
    return bool(result and len(re.findall(re.escape(result) + r"(?![-\w.$])", function)) > 1)


def inventory(path, compiler):
    dump = subprocess.run(
        [compiler, "-dumpbin", str(path)], check=True, capture_output=True, text=True
    ).stdout
    code = "\n".join(line.split(";", 1)[0] for line in dump.splitlines())
    operations = []
    for function in re.findall(r"^define\b[^\n]*\{\n(.*?)^\}", code, re.M | re.S):
        for match in ATOMICS.finditer(function):
            result, opcode, arguments = match.groups()
            operation = "compare_exchange"
            if opcode == "atomicBinOp":
                selector = arguments.split(",")[2].strip()
                number = re.fullmatch(r"i32 (\d+)", selector)
                index = int(number[1]) if number else -1
                operation = NAMES[index] if 0 <= index < len(NAMES) else f"unknown ({selector})"
            operations.append({
                "operation": operation, "form": "resource_handle",
                "result_referenced": referenced(result, function),
            })
        for result, opcode, operation, address_space in MEMORY_ATOMICS.findall(function):
            operations.append({
                "operation": "compare_exchange" if opcode == "cmpxchg" else operation,
                "form": "memory_pointer", "address_space": int(address_space or 0),
                "result_referenced": referenced(result, function),
            })
    return {
        "file": str(path),
        "sha256": hashlib.sha256(path.read_bytes()).hexdigest(),
        "atomics64": operations,
    }


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--dxc", default="dxc")
    parser.add_argument("shaders", nargs="+", type=Path)
    args = parser.parse_args()
    for shader in args.shaders:
        print(json.dumps(inventory(shader, args.dxc)))


if __name__ == "__main__":
    main()

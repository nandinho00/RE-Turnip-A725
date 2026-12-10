#!/usr/bin/env python3
"""Reassemble and verify a producer SPIR-V body captured by RE9SPV."""
import argparse
import re
from pathlib import Path

parser = argparse.ArgumentParser(description=__doc__)
parser.add_argument("log", type=Path)
parser.add_argument("output", type=Path)
parser.add_argument("--hash", default="a364b03f109a0ac2", dest="digest")
args = parser.parse_args()
digest = args.digest.lower()
expected_chunk = None
chunks = {}
length = None
for line in args.log.read_text(encoding="utf-8", errors="replace").splitlines():
    header = re.search(r"RE9SPV\s*:\s+producer hash=([0-9a-f]{16}) size=(\d+)", line)
    if header and header[1] == digest:
        length = int(header[2])
    chunk = re.search(r"RE9SPV\s*:\s+chunk ([0-9a-f]{16}) (\d+) ([0-9a-f]+)$", line)
    if not chunk or chunk[1] != digest:
        continue
    offset = int(chunk[2])
    encoded = chunk[3]
    if len(encoded) % 2:
        parser.error(f"truncated hex fragment at offset {offset} ({len(encoded)} digits)")
    if offset == 0:
        expected_chunk = len(encoded) // 2
    payload = bytes.fromhex(encoded)
    if offset in chunks and chunks[offset] != payload:
        parser.error(f"conflicting chunk at {offset}")
    chunks[offset] = payload

output = bytearray()
for offset, payload in sorted(chunks.items()):
    if length and expected_chunk and len(payload) != min(expected_chunk, length - offset):
        parser.error(f"truncated fragment at offset {offset} ({len(payload)} bytes)")
    if offset != len(output):
        parser.error(f"missing or overlapping chunk at {len(output)}")
    output.extend(payload)
if not length or length != len(output) or output[:4] != bytes.fromhex("03022307"):
    parser.error("missing or invalid SPIR-V body")
fingerprint = 0xCBF29CE484222325
for byte in output:
    fingerprint = ((fingerprint * 0x100000001B3) & 0xFFFFFFFFFFFFFFFF) ^ byte
if f"{fingerprint:016x}" != digest:
    parser.error("SPIR-V hash mismatch")
args.output.write_bytes(output)

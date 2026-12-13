#!/usr/bin/env python3
"""Reference-model checks, not scheduling measurements on the FD725."""

def lock_id(byte_offset):
    return (byte_offset >> 3) & 16383

def word64(hi, lo):
    return (hi << 32) | lo

# Alignment is at least 8 in both views. They address the same first word.
assert 0x1000 + 8 == 0x1008 + 0
assert lock_id(8) != lock_id(0)

# Two aliases can both see the original zero before interleaved exchanges.
a, b = word64(2, 0), word64(1, 0xffffffff)
seen_by_a = seen_by_b = 0
assert seen_by_a < a and seen_by_b < b
hi = lo = 0
lo = a & 0xffffffff
lo = b & 0xffffffff
hi = b >> 32
hi = a >> 32
assert word64(hi, lo) == word64(2, 0xffffffff) > max(a, b)
print("alias: split lock permits a value neither invocation submitted")

assert lock_id(0) == lock_id(131072)
assert lock_id(24) == lock_id(131072 + 24)
print("collision: the lock pattern repeats every 128 KiB, independent of descriptor")

# A permitted logical schedule: each time the candidate tries, a different
# critical section is already in progress. No fairness assumption guarantees
# this particular invocation a turn within the limit. As in the patch, all
# misses are counted once on the terminal branch; the payload is not updated.
current = word64(1, 9)
candidate = word64(2, 0)
tries = dropped = 0
for _ in range(1024):
    lock_held = True
    if not lock_held:
        current = max(current, candidate)
        break
    tries += 1
    if tries == 1024:
        dropped += 1
        break
assert current < candidate and dropped == 1
print("retry cap: the winning candidate can be omitted, regardless of dead return value")

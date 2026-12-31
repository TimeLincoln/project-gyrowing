#!/usr/bin/env python3
"""List code addresses the relocations take a pointer to, for SeedFunctions.java.

Usage: seeds.py RPX OUT
"""
import sys

sys.dont_write_bytecode = True

import rpx as rpxfile

rpx = rpxfile.Rpx(sys.argv[1])
base, size, body = rpx.sections[".text"]
seeds = set()
for site, target in rpx.refs:
    if base <= target < base + size and not target & 3:
        if base <= site < base + size:
            at = (site & ~3) - base
            word = int.from_bytes(body[at:at + 4], "big")
            if word >> 26 in (16, 18) and not word & 1:
                continue  # a plain branch stays inside its function
        seeds.add(target)
with open(sys.argv[2], "w") as f:
    f.writelines("%x\n" % s for s in sorted(seeds))

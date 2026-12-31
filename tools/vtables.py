#!/usr/bin/env python3
"""Which classes' method tables hold a function, and at which slot.

Usage: vtables.py ADDR [ADDR...]     (run from the project root, after map.py)
"""
import bisect
import collections
import csv
import struct
import sys

sys.dont_write_bytecode = True

import rpx as rpxfile


def main():
    rpx = rpxfile.Rpx("game/files/code/PRJ_030.rpx")
    with open("generated/classes.tsv") as f:
        rows = list(csv.DictReader(f, delimiter="\t"))
    tables = collections.defaultdict(list)
    for r in rows:
        for t in r["tables"].split():
            tables[int(t.split(":")[1], 16)].append(r["class"])
    starts = sorted(tables)
    by = rpx.refs_by_target()
    low, length, _ = rpx.sections[".rodata"]
    for arg in sys.argv[1:]:
        want = int(arg, 16)
        found = []
        for site in by.get(want, []):
            i = bisect.bisect_right(starts, site) - 1
            if low <= site < low + length and i >= 0 and site - starts[i] < 0x2000:
                slot = (site - 4 - starts[i]) // 8
                found.append("%s slot %#x" % ("/".join(tables[starts[i]][:4]), slot))
        print("%08x" % want, "; ".join(found[:8]) or "-")


if __name__ == "__main__":
    main()

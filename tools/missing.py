#!/usr/bin/env python3
"""Imports of the game that port/ has no handler for, with the functions that call each.

usage: python3 -I tools/missing.py [game.rpx]
"""
import collections
import pathlib
import re
import sys

ROOT = pathlib.Path(__file__).resolve().parent.parent
sys.path.insert(0, str(ROOT / "tools"))
import find  # noqa: E402
import rpx  # noqa: E402


def handled():
    names = set()
    for p in (ROOT / "port/runtime/src").rglob("*.c*"):
        for lib, name in re.findall(r"\bHLE\((\w+),\s*(\w+)\)", p.read_text(errors="replace")):
            names.add("%s.%s" % (lib, name))
    return names


def main():
    game = rpx.Rpx(sys.argv[1] if len(sys.argv) > 1 else ROOT / "game/files/code/PRJ_030.rpx")
    missing = sorted(set(game.imports.values()) - handled())
    short = {m.split(".", 1)[1]: m for m in missing}
    callers = collections.defaultdict(set)
    pattern = re.compile(r"\b(%s)\(" % "|".join(map(re.escape, short)))
    for (address, _), body in find.functions():
        for name in set(pattern.findall(body)):
            callers[short[name]].add(address)
    for m in missing:
        print("%3d  %-55s %s" % (len(callers[m]), m, " ".join(sorted(callers[m])[:4])))
    print("%d of %d imports have no handler" % (len(missing), len(set(game.imports.values()))))


if __name__ == "__main__":
    main()

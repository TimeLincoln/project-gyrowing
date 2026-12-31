#!/usr/bin/env python3
"""Search the decompiled text by function.

Usage: find.py REGEX [REGEX...]   names of functions whose text matches every regex
       find.py -p ADDR [ADDR...]  print those functions
       find.py -c ADDR [ADDR...]  who mentions each function (callers and pointers)
"""
import glob
import re
import sys


def functions():
    for path in sorted(glob.glob("generated/decomp/*.c")):
        with open(path, errors="replace") as f:
            for chunk in f.read().split("\n//=== "):
                head, _, body = chunk.removeprefix("//=== ").partition("\n")
                yield head.split(" ", 1), body


def main():
    args = sys.argv[1:]
    if args[0] == "-p":
        want = {a.lower().removeprefix("0x").zfill(8) for a in args[1:]}
        for (addr, name), body in functions():
            if addr in want:
                print("//=== %s %s (%d lines)\n%s" % (addr, name, body.count("\n"), body.strip()))
        return
    if args[0] == "-c":
        want = {a.lower().removeprefix("0x").zfill(8): [] for a in args[1:]}
        for (addr, name), body in functions():
            for target in set(re.findall(r"(?:FUN|LAB|_)_?(0[0-9a-f]{7})\b", body)):
                if target in want and target != addr:
                    want[target].append(name if len(name) < 70 else addr + " " + name[-60:])
        for target, who in want.items():
            print(target, len(who), ", ".join(who[:14]))
        return
    patterns = [re.compile(a) for a in args]
    for (addr, name), body in functions():
        if all(p.search(body) for p in patterns):
            print(addr, name, body.count("\n"))


if __name__ == "__main__":
    main()

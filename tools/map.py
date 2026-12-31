#!/usr/bin/env python3
"""Assign every function of the executable a feature, with the evidence for it.

Usage: map.py RPX FUNCTIONS_TSV OUTDIR
Writes OUTDIR/map.tsv (every function) and OUTDIR/classes.tsv.
Evidence, strongest first:
  state    a method of a named state registered by a class
  factory  a class's factory function
  method   in the method table of exactly the classes of one feature
  library  calls a Wii U library of one system
  guess    a state whose method table was chosen by code layout
  near     lies between functions already assigned to the same feature
  callers  every direct caller has the same feature
"""
import bisect
import collections
import os
import re
import struct
import sys

sys.dont_write_bytecode = True

import classes
import features
import rpx as rpxfile
import trace

SLOTS = ("enter", "update", "exit")


def main():
    rpx = rpxfile.Rpx(sys.argv[1])
    code = trace.Code(rpx, sys.argv[2])
    out = sys.argv[3]
    found = classes.Classes(rpx, code)
    fns = code.functions

    owner = {}  # function -> (feature, label, evidence)

    def assign(addr, feature, label, evidence):
        if addr in fns and feature and addr not in owner:
            owner[addr] = (feature, label, evidence)

    base, size, body = rpx.sections[".text"]

    def containing(addr):
        i = bisect.bisect_right(code.starts, addr) - 1
        start = code.starts[i]
        return start if addr < start + fns[start] else None

    strings = collections.defaultdict(set)  # function -> strings it refers to
    for site, target in rpx.refs:
        if base <= site < base + size:
            text = rpx.string(target, 4)
            f = containing(site)
            if text and f:
                strings[f].add(text)
    # A manager's accessor names it: "XxxMgr" beside "create singleton twice".
    singletons = sorted((f, t) for f, texts in strings.items() for t in texts
                        if t.endswith("Mgr") and any("singleton" in o for o in texts))

    def manager(unit):
        """The singleton whose accessor sits just before a unit's initialiser."""
        near = [n for f, n in singletons if 0 < unit - f < 0x200]
        return near[-1] if near else None

    by_unit = collections.defaultdict(list)
    for unit, name, factory, tables in found.registrations:
        by_unit[unit].append((name, tables))

    # States. A table position is given by each member pointer.
    members = collections.defaultdict(list)
    for unit, _, _, pointers in found.states:
        members[unit] += pointers
    guessed = {u: found.nearby_table(u, m) for u, m in members.items() if u not in by_unit}
    state_feature = collections.defaultdict(collections.Counter)
    for unit, _, name, pointers in found.states:
        cls, short = name.split("::", 1)
        short = short.removeprefix("StateID_")
        here = by_unit.get(unit, [])
        matching = [c for c in here if not cls or c[0] == cls] or here
        for slot, (first, second) in enumerate(pointers):
            targets = collections.defaultdict(list)  # function -> classes
            for class_name, tables in matching:
                target = found.method(tables.get(second), first, second)
                if target:
                    targets[target].append(class_name)
            evidence = "state"
            if not matching:
                target = found.method(guessed.get(unit), first, second)
                if target:
                    targets[target] = []
                    evidence = "guess"
            for target, names in targets.items():
                if fns[target] <= 4:
                    continue  # empty methods are shared between unrelated states
                feats = {features.feature(n) for n in names}
                feature = (features.feature(name) if features.feature(name) == "second screen"
                           else feats.pop() if len(feats) == 1
                           else features.feature(cls or name))
                who = cls or "/".join(sorted(names)[:3]) or manager(unit) or "unit_%08x" % unit
                if not feature and not names:
                    feature = features.feature(manager(unit) or "")
                assign(target, feature or "unsorted state", "%s::%s.%s" % (who, short, SLOTS[slot]),
                       evidence)
                state_feature[unit][feature] += 1

    for unit, name, factory, tables in found.registrations:
        assign(factory, features.feature(name), name + ".create", "factory")

    # Method tables: {this adjustment, function} entries, ending at the next table.
    starts = sorted({t for s in found.stored.values() for t in s}
                    | {t for _, _, _, tables in found.registrations for t in tables.values()})
    ends = dict(zip(starts, starts[1:]))
    users = collections.defaultdict(set)  # function -> classes holding it
    for _, name, _, tables in found.registrations:
        for table in tables.values():
            at = table + 8
            while at < ends.get(table, table + 0x2000):
                raw = rpx.read(at, 8)
                if len(raw) < 8:
                    break
                adjust, target = struct.unpack(">II", raw)
                if target not in fns:
                    break
                users[target].add(name)
                at += 8
    for target, names in users.items():
        if fns[target] <= 8:
            continue
        feats = {features.feature(n) for n in names}
        if len(feats) == 1 and None not in feats:
            assign(target, feats.pop(), sorted(names)[0] + " method", "method")
        elif all(n.startswith("Player") for n in names):
            assign(target, "player, common", "player method", "method")

    # Library calls.
    calls = collections.defaultdict(set)   # caller -> callees
    library = collections.defaultdict(set)  # function -> imports
    for site, target in rpx.refs:
        if target in rpx.imports and base <= site < base + size:
            f = containing(site)
            if f:
                library[f].add(rpx.imports[target])
    for f in code.starts:
        for i, word in code.words(f):
            if word >> 26 == 18 and word & 1:
                calls[f].add(trace.branch(f + 4 * i, word))
    for f, names in library.items():
        for feature, pattern in features.IMPORTS:
            if any(re.search(pattern, n) for n in names):
                assign(f, feature, "calls " + sorted(names)[0], "library")
                break

    for f, name in singletons:
        assign(f, features.feature(name), name + " accessor", "string")
    for f, texts in sorted(strings.items()):
        for feature, pattern in features.STRINGS:
            hits = sorted(t for t in texts if re.search(pattern, t))
            if hits:
                assign(f, feature, 'uses "%s"' % hits[0], "string")
                break

    # Between two neighbours of the same feature.
    known = dict(owner)
    previous = None
    pending = []
    for f in code.starts:
        if f in known:
            if previous and known[previous][0] == known[f][0] and f - previous < 0x4000:
                for p in pending:
                    assign(p, known[f][0], "", "near")
            previous, pending = f, []
        else:
            pending.append(f)

    # Every direct caller agrees.
    callers = collections.defaultdict(set)
    for f, targets in calls.items():
        for t in targets:
            callers[t].add(f)
    changed = True
    while changed:
        changed = False
        for f in code.starts:
            if f not in owner and callers[f] and all(c in owner for c in callers[f]):
                feats = {owner[c][0] for c in callers[f]}
                if len(feats) == 1:
                    assign(f, feats.pop(), "", "callers")
                    changed = True

    os.makedirs(out, exist_ok=True)
    with open(os.path.join(out, "map.tsv"), "w") as f:
        f.write("address\tsize\tfeature\tevidence\tname\tlibrary\n")
        for addr in code.starts:
            feature, label, evidence = owner.get(addr, ("", "", ""))
            f.write("%08x\t%d\t%s\t%s\t%s\t%s\n" % (
                addr, fns[addr], feature, evidence, label, ",".join(sorted(library.get(addr, ())))))
    with open(os.path.join(out, "classes.tsv"), "w") as f:
        f.write("class\tfeature\tinitialiser\tfactory\ttables\n")
        for unit, name, factory, tables in sorted(found.registrations, key=lambda c: c[1]):
            f.write("%s\t%s\t%08x\t%08x\t%s\n" % (
                name, features.feature(name) or "", unit, factory,
                " ".join("%x:%08x" % t for t in sorted(tables.items()))))

    total = collections.Counter()
    for addr, (feature, _, evidence) in owner.items():
        total[feature] += 1
    print(len(code.starts), "functions,", len(owner), "assigned")
    print(dict(collections.Counter(e for _, _, e in owner.values())))
    for feature, n in total.most_common():
        print("%6d %9d  %s" % (n, sum(fns[a] for a, o in owner.items() if o[0] == feature), feature))


if __name__ == "__main__":
    main()

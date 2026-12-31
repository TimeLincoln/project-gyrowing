"""Find the game's registered classes, their method tables and their states."""
import struct
import sys

import trace

REGISTER_CLASS = 0x0276A338  # the class registration call made by static initialisers
VTABLE_AT = 0x90             # offset of the method table pointer in a game object


def constant(value):
    return value[1] if value and value[0] is None else None


class Classes:
    def __init__(self, rpx, code):
        self.rpx, self.code = rpx, code
        self.globals = {}       # address -> (value, function that stored it)
        self.registrations = [] # (initialiser, name, factory)
        self._tables = {}
        self.stored = {}        # offset -> method tables written there anywhere
        data = rpx.sections[".data"]
        self.data_end = data[0] + data[1]
        sys.setrecursionlimit(10000)
        for start in code.starts:
            trace.trace(code, start, self._store(start), self._call(start))
        self.states = self._states()
        for c in self.registrations:
            c.append(self.tables(c[2]))

    def _store(self, start):
        def on_store(pc, tag, offset, value):
            if tag is None and constant(value) is not None:
                self.globals[offset] = (value[1], start)
            elif tag is not None and constant(value) is not None and 0 <= offset < 0x1000 \
                    and 0x10000000 <= value[1] < self.data_end:
                self.stored.setdefault(offset, set()).add(value[1])
        return on_store

    def _call(self, start):
        def on_call(pc, target, regs):
            if target == REGISTER_CLASS:
                factory, name = constant(regs.get(5)), constant(regs.get(10))
                if factory and name and self.rpx.string(name):
                    self.registrations.append([start, self.rpx.string(name), factory])
        return on_call

    def tables(self, func, seen=()):
        """offset -> method table that a function (or its base constructors) puts in the
        object it builds: its first argument, or what it first allocates."""
        if func in self._tables:
            return self._tables[func]
        if func not in self.code.functions or func in seen or len(seen) > 24:
            return {}
        found = {}
        own = [("arg", 3)]

        def on_store(pc, tag, offset, value):
            table = constant(value)
            if tag in own and table and 0x10000000 <= table < self.data_end and offset < 0x1000:
                found[offset] = table

        def on_call(pc, target, regs):
            if len(own) == 1:
                own.append(("ret", pc))
            this = regs.get(3)
            if this and this[0] in own and this[1] == 0:
                found.update(self.tables(target, (*seen, func)))
                return this  # a constructor returns its object
            return None

        trace.trace(self.code, func, on_store, on_call)
        self._tables[func] = found
        return found

    def nearby_table(self, unit, members):
        """For a unit that registers states but no class: the table whose methods at
        these slots all resolve closest to the unit's code. A guess from layout."""
        offsets = {second for _, second in members}
        if len(offsets) != 1:
            return None
        best = None
        for table in self.stored.get(offsets.pop(), ()):
            found = [self.method(table, f, s) for f, s in members]
            if all(found):
                spread = sorted(abs(a - unit) for a in found)[len(found) // 2]
                if best is None or spread < best[0]:
                    best = (spread, table)
        return best[1] if best and best[0] < 0x40000 else None

    def method(self, table, first, second):
        """Resolve a Green Hills member pointer against a method table."""
        if first & 0xFFFF == 0xFFFF:
            return second if second in self.code.functions else None
        if not table or not 0 < first < 0x400:
            return None
        raw = self.rpx.read(table + first * 8 + 4, 4)
        target = struct.unpack(">I", raw)[0] if len(raw) == 4 else 0
        return target if target in self.code.functions else None

    def _states(self):
        out = []  # (initialiser, record, name, [three (first, second) member pointers])
        for address, (value, start) in sorted(self.globals.items()):
            text = self.rpx.string(value)
            if not text or "StateID_" not in text:
                continue
            words = [self.globals.get(address + 8 + 4 * i, (None, None))[0] for i in range(6)]
            if None in words[::2]:
                continue
            out.append((start, address, text, [(words[i], words[i + 1] or 0) for i in (0, 2, 4)]))
        return out

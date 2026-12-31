"""Follow the constants a PowerPC function stores and passes to calls.

A single straight pass: branches are not followed. That is enough for the compiler's
constructors and static initialisers, which are what this reads.
"""
import struct


def s16(v):
    return v - 0x10000 if v & 0x8000 else v


def branch(pc, word):
    disp = word & 0x03FFFFFC
    return (pc + disp - (0x04000000 if disp & 0x02000000 else 0)) & 0xFFFFFFFF


class Code:
    def __init__(self, rpx, functions_tsv):
        self.rpx = rpx
        self.base, self.size, self.body = rpx.sections[".text"]
        self.functions = {}
        with open(functions_tsv) as f:
            for line in f:
                addr, size, _ = line.split("\t")
                addr = int(addr, 16)
                if self.base <= addr < self.base + self.size:
                    self.functions[addr] = int(size)
        self.starts = sorted(self.functions)

    def words(self, start):
        size = self.functions[start]
        raw = self.body[start - self.base:start - self.base + size]
        return enumerate((w for (w,) in struct.iter_unpack(">I", raw[:len(raw) & ~3])))


def trace(code, start, on_store, on_call):
    """Values are (tag, offset): tag None is a constant, anything else an unknown base."""
    regs = {i: (("arg", i), 0) for i in range(3, 11)}
    stack = {}  # byte offset from r1 -> constant byte
    for i, w in code.words(start):
        pc = start + i * 4
        op, rd, ra, imm = w >> 26, w >> 21 & 31, w >> 16 & 31, w & 0xFFFF
        if op in (14, 15):  # addi, addis
            add = s16(imm) << (16 if op == 15 else 0)
            src = (None, 0) if ra == 0 else regs.get(ra)
            if src is None:
                regs.pop(rd, None)
            else:
                value = src[1] + add
                regs[rd] = (src[0], value & 0xFFFFFFFF if src[0] is None else value)
        elif op in (12, 13):  # addic, addic. (r0 is a register here, not zero)
            src = regs.get(ra)
            if src is None:
                regs.pop(rd, None)
            else:
                value = src[1] + s16(imm)
                regs[rd] = (src[0], value & 0xFFFFFFFF if src[0] is None else value)
        elif op in (24, 25):  # ori, oris
            src = regs.get(rd)
            if src and src[0] is None:
                regs[ra] = (None, src[1] | imm << (16 if op == 25 else 0))
            else:
                regs.pop(ra, None)
        elif op == 31:
            xo, rb = w >> 1 & 0x3FF, w >> 11 & 31
            if xo == 444 and rd == rb:  # mr
                if rd in regs:
                    regs[ra] = regs[rd]
                else:
                    regs.pop(ra, None)
            else:
                regs.pop(ra if xo in (444, 28, 824, 24, 536) else rd, None)
        elif op in (36, 37, 38, 44):  # stw, stwu, stb, sth
            target, value = regs.get(ra), regs.get(rd)
            if ra == 1:
                width = {36: 4, 37: 4, 38: 1, 44: 2}[op]
                known = value and value[0] is None
                raw = (value[1] & (1 << 8 * width) - 1).to_bytes(width, "big") if known else None
                for k in range(width):
                    if raw:
                        stack[s16(imm) + k] = raw[k]
                    else:
                        stack.pop(s16(imm) + k, None)
            elif target:
                on_store(pc, target[0], (target[1] + s16(imm)) & 0xFFFFFFFF
                         if target[0] is None else target[1] + s16(imm), value)
            if op == 37 and target and ra != 1:
                regs[ra] = (target[0], target[1] + s16(imm))
        elif op in (32, 33, 34, 40, 42):  # loads
            if not (ra == 1 and rd >= 14):  # an epilogue restoring a saved register
                regs.pop(rd, None)
            if op == 32 and ra == 1 and all(s16(imm) + k in stack for k in range(4)):
                regs[rd] = (None, int.from_bytes(bytes(stack[s16(imm) + k] for k in range(4)), "big"))
        elif op == 18 and (w & 1 or not start <= branch(pc, w) < start + code.functions[start]):
            result = on_call(pc, branch(pc, w), regs)
            for r in (0, *range(3, 13)):
                regs.pop(r, None)
            regs[3] = result or (("ret", pc), 0)
        elif op in (20, 21, 23, 26, 27, 28, 29):
            regs.pop(ra, None)
        elif op in (7, 8):
            regs.pop(rd, None)

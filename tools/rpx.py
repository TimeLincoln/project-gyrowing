"""Read an RPX: sections, imports and the references its relocations record."""
import collections
import struct
import zlib

# Relocation types that name an address: ADDR32, ADDR16_LO, ADDR16_HI, ADDR16_HA, REL24
# and the Green Hills split relative pairs.
RELOC_TYPES = {1, 4, 5, 6, 10, 11, 251, 252, 253}
IMPORTS = 0xC0000000


class Rpx:
    def __init__(self, path):
        with open(path, "rb") as f:
            d = f.read()
        shoff = struct.unpack_from(">I", d, 0x20)[0]
        ent, num, strx = struct.unpack_from(">HHH", d, 0x2E)
        heads = [struct.unpack_from(">10I", d, shoff + i * ent) for i in range(num)]
        bodies = []
        for _, kind, flags, _, off, size, *_ in heads:
            if kind == 8 or not off:
                bodies.append(b"")
                continue
            body = d[off:off + size]
            if flags & 0x08000000:
                body = zlib.decompress(body[4:])
            bodies.append(body)
        names = [self._str(bodies[strx], h[0]) for h in heads]
        self.sections = {n: (h[3], h[5] if h[1] == 8 else len(b), b)
                         for n, h, b in zip(names, heads, bodies) if n}

        symbols = {}  # section index -> [(value, name)]
        self.imports = {}  # address -> "library.function"
        for i, h in enumerate(heads):
            if h[1] != 2:
                continue
            strings = bodies[h[6]]
            table = []
            for name, value, _, info, _, shndx in struct.iter_unpack(">IIIBBH", bodies[i]):
                text = self._str(strings, name)
                table.append(value)
                if value >= IMPORTS and info & 15 in (1, 2) and shndx < num and "import_" in names[shndx]:
                    library = names[shndx].split("_", 1)[1].removesuffix(".rpl")
                    self.imports[value] = library + "." + text
            symbols[i] = table

        self.refs = []  # (site, target)
        for i, h in enumerate(heads):
            if h[1] != 4:
                continue
            table = symbols[h[6]]
            for site, info, addend in struct.iter_unpack(">IIi", bodies[i]):
                if info & 0xFF in RELOC_TYPES:
                    self.refs.append((site, (table[info >> 8] + addend) & 0xFFFFFFFF))
        self.refs.sort()

    @staticmethod
    def _str(table, at):
        return table[at:table.index(b"\0", at)].decode("latin1")

    def read(self, addr, size):
        for base, length, body in self.sections.values():
            if base <= addr < base + length and body:
                return body[addr - base:addr - base + size]
        return b""

    def string(self, addr, minimum=3):
        """The printable NUL-terminated string at addr, or None."""
        base, length, body = self.sections[".rodata"]
        if not base <= addr < base + length:
            base, length, body = self.sections[".data"]
            if not base <= addr < base + length:
                return None
        end = body.find(b"\0", addr - base)
        raw = body[addr - base:end]
        if len(raw) < minimum or any(c < 0x20 or c > 0x7E for c in raw):
            return None
        return raw.decode()

    def refs_by_target(self):
        out = collections.defaultdict(list)
        for site, target in self.refs:
            out[target].append(site)
        return out

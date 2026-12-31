#!/usr/bin/env python3
"""List or extract files of a CRI CPK archive.

usage: python3 -I tools/cpk.py ARCHIVE [REGEX [OUTDIR]]
"""
import pathlib
import re
import struct
import sys


def utf_table(data):
    """Rows of an @UTF table, as dictionaries."""
    assert data[:4] == b"@UTF", "encrypted or not a table"
    size = struct.unpack_from(">I", data, 4)[0]
    body = data[8:8 + size]
    rows_off, strings_off, data_off, _, columns, row_size, rows = struct.unpack_from(">IIIIHHI", body, 0)

    def string(off):
        start = strings_off + off
        return body[start:body.index(b"\0", start)].decode("utf-8", "replace")

    formats = {0: ">B", 1: ">b", 2: ">H", 3: ">h", 4: ">I", 5: ">i", 6: ">Q", 7: ">q", 8: ">f", 9: ">d"}

    def value(kind, pos):
        if kind in formats:
            f = formats[kind]
            return struct.unpack_from(f, body, pos)[0], pos + struct.calcsize(f)
        if kind == 0xA:
            return string(struct.unpack_from(">I", body, pos)[0]), pos + 4
        off, length = struct.unpack_from(">II", body, pos)
        return body[data_off + off:data_off + off + length], pos + 8

    pos, schema = 24, []
    for _ in range(columns):
        flags = body[pos]
        name = string(struct.unpack_from(">I", body, pos + 1)[0])
        pos += 5
        constant = None
        if flags & 0x20:
            constant, pos = value(flags & 0xF, pos)
        schema.append((name, flags & 0xF, flags & 0x40, constant))
    out = []
    for r in range(rows):
        p, row = rows_off + r * row_size, {}
        for name, kind, per_row, constant in schema:
            if per_row:
                row[name], p = value(kind, p)
            else:
                row[name] = constant
        out.append(row)
    return out


def chunk(f, offset):
    f.seek(offset)
    head = f.read(16)
    return utf_table(f.read(struct.unpack_from("<Q", head, 8)[0]))


def files(f):
    header = chunk(f, 0)[0]
    base = min(x for x in (header.get("TocOffset"), header.get("ContentOffset")) if x)
    for row in chunk(f, header["TocOffset"]):
        name = "/".join(x for x in (row.get("DirName"), row["FileName"]) if x)
        yield name, base + row["FileOffset"], row["FileSize"], row.get("ExtractSize") or row["FileSize"]


def decompress(data):
    """CRILAYLA: LZ read backwards from the end; the first 0x100 bytes are stored apart."""
    if data[:8] != b"CRILAYLA":
        return data
    size, header = struct.unpack_from("<II", data, 8)
    out = bytearray(size)
    pos, bits, count, written = header + 15, 0, 0, 0

    def take(n):
        nonlocal pos, bits, count
        while count < n:
            bits = (bits << 8) | data[pos]
            pos -= 1
            count += 8
        count -= n
        v = (bits >> count) & ((1 << n) - 1)
        bits &= (1 << count) - 1
        return v

    end = size - 1
    while written < size:
        if take(1):
            source = end - written + take(13) + 3
            length = 3
            for width in (2, 3, 5, 8):
                step = take(width)
                length += step
                if step != (1 << width) - 1:
                    break
            else:
                while True:
                    step = take(8)
                    length += step
                    if step != 255:
                        break
            for _ in range(length):
                out[end - written] = out[source]
                source -= 1
                written += 1
        else:
            out[end - written] = take(8)
            written += 1
    return data[header + 16:header + 16 + 0x100] + bytes(out)


def main():
    pattern = re.compile(sys.argv[2] if len(sys.argv) > 2 else "")
    outdir = pathlib.Path(sys.argv[3]) if len(sys.argv) > 3 else None
    with open(sys.argv[1], "rb") as f:
        for name, offset, size, full in files(f):
            if not pattern.search(name):
                continue
            if not outdir:
                print("%9d  %s" % (full, name))
                continue
            target = (outdir / name).resolve()
            assert target.is_relative_to(outdir.resolve()), name
            target.parent.mkdir(parents=True, exist_ok=True)
            f.seek(offset)
            target.write_bytes(decompress(f.read(size)))


if __name__ == "__main__":
    main()

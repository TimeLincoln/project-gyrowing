#!/usr/bin/env python3
"""Extract a Wii U disc image (.wux or .wud).

Usage: extract.py IMAGE KEYDIR [OUTDIR]
KEYDIR holds game.key and common.key (16 bytes each). Without OUTDIR, only lists.
Needs the `cryptography` package.
"""
import hashlib
import os
import struct
import sys

from cryptography.hazmat.primitives.ciphers import Cipher, algorithms, modes

SECTOR = 0x8000
ZERO = bytes(16)


def u32(data, at):
    return struct.unpack_from(">I", data, at)[0]


def decrypt(key, iv, data):
    d = Cipher(algorithms.AES(key), modes.CBC(iv)).decryptor()
    return d.update(data) + d.finalize()


class Image:
    def __init__(self, path):
        self.f = open(path, "rb")
        head = self.f.read(32)
        self.wux = head[:4] == b"WUX0"
        if self.wux:
            sec = struct.unpack_from("<I", head, 8)[0]
            size = struct.unpack_from("<Q", head, 16)[0]
            count = (size + sec - 1) // sec
            self.index = struct.unpack("<%dI" % count, self.f.read(4 * count))
            self.sec = sec
            self.base = (32 + 4 * count + sec - 1) // sec * sec

    def read(self, offset, size):
        if not self.wux:
            self.f.seek(offset)
            return self.f.read(size)
        out = bytearray()
        while size:
            n, skip = divmod(offset, self.sec)
            take = min(size, self.sec - skip)
            self.f.seek(self.base + self.index[n] * self.sec + skip)
            out += self.f.read(take)
            offset += take
            size -= take
        return bytes(out)


class Partition:
    def __init__(self, image, start, key, title=False):
        self.image, self.key, self.title = image, key, title
        head = image.read(start, 0x20)
        if u32(head, 0) != 0xCC93A4F5:
            raise ValueError("no partition header at %#x" % start)
        self.data = start + u32(head, 4)
        fst = decrypt(key, ZERO, image.read(self.data, SECTOR))
        if fst[:4] != b"FST\0":
            raise ValueError("FST does not decrypt (wrong key?) at %#x" % start)
        factor, clusters = u32(fst, 4), u32(fst, 8)
        table = 0x20 + clusters * 0x20
        total = u32(fst, table + 8)
        # The FST can exceed one sector.
        need = table + total * 0x10 + 0x40000
        fst = decrypt(key, ZERO, image.read(self.data, -(-need // SECTOR) * SECTOR))
        self.factor = factor
        self.clusters = [(u32(fst, 0x20 + i * 0x20), fst[0x20 + i * 0x20 + 0x14])
                         for i in range(clusters)]
        names = table + total * 0x10
        self.files = []
        ends, path = [total], []
        for i in range(1, total):
            while i >= ends[-1]:
                ends.pop()
                path.pop()
            at = table + i * 0x10
            word, offset, size = u32(fst, at), u32(fst, at + 4), u32(fst, at + 8)
            flags, cluster = struct.unpack_from(">HH", fst, at + 12)
            kind = word >> 24
            begin = names + (word & 0xFFFFFF)
            name = fst[begin:fst.index(b"\0", begin)].decode()
            if name in ("", ".", "..") or "/" in name:
                raise ValueError("unsafe name in FST: %r" % name)
            if kind & 1:
                ends.append(size)
                path.append(name)
            elif not kind & 0x80:
                if not flags & 4:
                    offset *= factor
                self.files.append(("/".join(path + [name]), offset, size, flags, cluster))

    def blocks(self, offset, size, flags, cluster):
        sector, hash_type = self.clusters[cluster]
        base = self.data + max(sector - 1, 0) * SECTOR
        if hash_type == 2:
            n, skip = divmod(offset, 0xFC00)
            while size:
                raw = self.image.read(base + n * 0x10000, 0x10000)
                hashes = decrypt(self.key, ZERO, raw[:0x400])
                h0 = hashes[(n % 16) * 20:(n % 16) * 20 + 20]
                data = decrypt(self.key, h0[:16], raw[0x400:])
                if hashlib.sha1(data).digest() != h0:
                    raise ValueError("hash mismatch in cluster %d block %d" % (cluster, n))
                part = data[skip:skip + size]
                yield part
                size -= len(part)
                skip = 0
                n += 1
        else:
            n, skip = divmod(offset, SECTOR)
            while size:
                pos = n * SECTOR
                if not self.title:  # the disc's own partitions (SI)
                    iv = bytes(8) + struct.pack(">Q", pos >> 16)
                elif pos:  # title contents are one CBC stream
                    iv = self.image.read(base + pos - 16, 16)
                else:
                    iv = struct.pack(">H", cluster) + bytes(14)
                data = decrypt(self.key, iv, self.image.read(base + pos, SECTOR))
                part = data[skip:skip + size]
                yield part
                size -= len(part)
                skip = 0
                n += 1


def main():
    image = Image(sys.argv[1])
    keys = {}
    for name in ("game", "common"):
        with open(os.path.join(sys.argv[2], name + ".key"), "rb") as f:
            keys[name] = f.read()
    out = sys.argv[3] if len(sys.argv) > 3 else None

    toc = decrypt(keys["game"], ZERO, image.read(0x18000, SECTOR))
    if u32(toc, 0) != 0xCCA6E67B:
        raise SystemExit("disc key does not match this image")
    partitions = {}
    for i in range(u32(toc, 0x1C)):
        entry = toc[0x800 + i * 0x80:0x880 + i * 0x80]
        partitions[entry[:0x19].split(b"\0")[0].decode()] = u32(entry, 0x20) * SECTOR

    si = Partition(image, partitions["SI"], keys["game"])
    for path, offset, size, flags, cluster in si.files:
        if not path.endswith("title.tik"):
            continue
        ticket = b"".join(si.blocks(offset, size, flags, cluster))
        title = ticket[0x1DC:0x1E4]
        name = "GM" + title.hex().upper()
        # Only the game itself; the disc also carries system titles.
        start = next((s for p, s in partitions.items() if p.startswith(name)), None)
        if start is None or title[:4] != bytes.fromhex("00050000"):
            continue
        key = decrypt(keys["common"], title + bytes(8), ticket[0x1BF:0x1CF])
        part = Partition(image, start, key, title=True)
        total = sum(f[2] for f in part.files)
        print("%s: %d files, %d bytes" % (name, len(part.files), total))
        for fpath, foffset, fsize, fflags, fcluster in part.files:
            if not out:
                print("%12d  %s" % (fsize, fpath))
                continue
            dest = os.path.join(out, fpath)
            os.makedirs(os.path.dirname(dest), exist_ok=True)
            with open(dest, "wb") as f:
                for chunk in part.blocks(foffset, fsize, fflags, fcluster):
                    f.write(chunk)


if __name__ == "__main__":
    main()

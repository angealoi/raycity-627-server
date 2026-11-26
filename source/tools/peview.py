"""Read-only view of a 32-bit PE file by virtual address (used by check_hooks.py and for manual inspection)."""
import struct


class PeView:
    def __init__(self, path):
        self.d = open(path, "rb").read()
        d = self.d
        pe = struct.unpack_from("<I", d, 0x3C)[0]
        ns = struct.unpack_from("<H", d, pe + 6)[0]
        so = struct.unpack_from("<H", d, pe + 20)[0]
        self.base = struct.unpack_from("<I", d, pe + 24 + 28)[0]
        self.secs = []
        o = pe + 24 + so
        for _ in range(ns):
            name = d[o:o + 8].rstrip(b"\0")
            vs, va, rs, ro = struct.unpack_from("<IIII", d, o + 8)
            self.secs.append((name, va, vs, ro, rs))
            o += 40

    def offset(self, va):
        r = va - self.base
        for _, sva, vs, ro, rs in self.secs:
            if sva <= r < sva + max(vs, rs):
                if r - sva >= rs:
                    return None  # uninitialised tail (bss)
                return ro + r - sva
        return None

    def read(self, va, n):
        f = self.offset(va)
        if f is None:
            raise ValueError("address 0x%X not backed by file data" % va)
        return self.d[f:f + n]

    def u32(self, va):
        return struct.unpack("<I", self.read(va, 4))[0]

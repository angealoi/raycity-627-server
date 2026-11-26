#!/usr/bin/env python3
"""pe_add_import.py - add one DLL import to a 32-bit PE without touching existing sections.

  pe_add_import.py <in.exe> <out.exe> --dll NAME.dll --func EXPORT [--expect-sha256 HEX]
  pe_add_import.py --verify <orig.exe> <patched.exe> [--dll NAME.dll --func EXPORT]

What the patch changes (and nothing else):
  * a new section ".rc627" (RW, initialised data) appended after the last section; it holds a copy of the
    import descriptor table (old entries + one new + terminator), the new ILT/IAT, hint/name and DLL name;
  * COFF NumberOfSections, OptionalHeader SizeOfInitializedData, SizeOfImage, CheckSum,
    DataDirectory[1] (import table);
  * one new 40-byte section header in the gap behind the existing headers.
Existing descriptors keep their FirstThunk/OriginalFirstThunk RVAs, so every old IAT address is unchanged.
DataDirectory[12] (IAT) is left as is. The input file is only read; the output path must not exist
(unless --force-overwrite-output is given, which still refuses to write onto the input).
Pure python, stdlib only.
"""
import argparse
import hashlib
import os
import struct
import sys

SECTION_NAME = b".rc627\0\0"
SECTION_CHARS = 0xC0000040  # INITIALIZED_DATA | READ | WRITE


class PeError(Exception):
    pass


def align_up(v, a):
    return (v + a - 1) // a * a


class Pe:
    """Minimal PE32 view over a bytes object."""

    def __init__(self, data):
        self.d = data
        if len(data) < 0x40 or data[:2] != b"MZ":
            raise PeError("not an MZ file")
        self.e = struct.unpack_from("<I", data, 0x3C)[0]
        if self.e + 24 > len(data) or data[self.e:self.e + 4] != b"PE\0\0":
            raise PeError("no PE signature")
        e = self.e
        self.machine, self.nsec = struct.unpack_from("<HH", data, e + 4)
        self.soh = struct.unpack_from("<H", data, e + 20)[0]
        self.opt = e + 24
        magic = struct.unpack_from("<H", data, self.opt)[0]
        if magic != 0x10B:
            raise PeError("not PE32 (magic 0x%X)" % magic)
        if self.machine != 0x14C:
            raise PeError("not x86 (machine 0x%X)" % self.machine)
        o = self.opt
        self.image_base = struct.unpack_from("<I", data, o + 28)[0]
        self.sec_align = struct.unpack_from("<I", data, o + 32)[0]
        self.file_align = struct.unpack_from("<I", data, o + 36)[0]
        self.size_of_image = struct.unpack_from("<I", data, o + 56)[0]
        self.size_of_headers = struct.unpack_from("<I", data, o + 60)[0]
        self.nrva = struct.unpack_from("<I", data, o + 92)[0]
        self.dd = o + 96
        self.sec_table = o + self.soh
        self.sections = []
        for i in range(self.nsec):
            n, vs, va, rs, rp = struct.unpack_from("<8sIIII", data, self.sec_table + 40 * i)
            ch = struct.unpack_from("<I", data, self.sec_table + 40 * i + 36)[0]
            self.sections.append(dict(name=n, vsize=vs, va=va, rsize=rs, raw=rp, chars=ch))

    def dir(self, i):
        if i >= self.nrva:
            return 0, 0
        return struct.unpack_from("<II", self.d, self.dd + 8 * i)

    def rva_to_off(self, rva):
        for s in self.sections:
            ext = max(s["vsize"], s["rsize"])
            if s["va"] <= rva < s["va"] + ext:
                off = rva - s["va"]
                if off >= s["rsize"]:
                    raise PeError("RVA 0x%X is in the zero-filled tail of %r" % (rva, s["name"]))
                return s["raw"] + off
        # headers
        if rva < self.size_of_headers:
            return rva
        raise PeError("RVA 0x%X is not in any section" % rva)

    def cstr(self, rva):
        off = self.rva_to_off(rva)
        end = self.d.index(b"\0", off)
        return self.d[off:end]

    def import_descriptors(self):
        rva, size = self.dir(1)
        if not rva:
            return []
        off = self.rva_to_off(rva)
        out = []
        while True:
            if off + 20 > len(self.d):
                raise PeError("import table runs off the file")
            raw = self.d[off:off + 20]
            if raw == b"\0" * 20:
                break
            oft, ts, fc, name, ft = struct.unpack("<IIIII", raw)
            out.append(dict(raw=raw, oft=oft, ts=ts, fc=fc, name=name, ft=ft))
            off += 20
        return out

    def imports(self):
        """[(dll_name, [func names or '#ordinal'])] read independently of the loader's cached view."""
        res = []
        for ds in self.import_descriptors():
            dll = self.cstr(ds["name"]).decode("ascii", "replace")
            thunk = ds["oft"] or ds["ft"]
            funcs = []
            off = self.rva_to_off(thunk)
            while True:
                v = struct.unpack_from("<I", self.d, off)[0]
                if v == 0:
                    break
                if v & 0x80000000:
                    funcs.append("#%d" % (v & 0xFFFF))
                else:
                    funcs.append(self.cstr(v + 2).decode("ascii", "replace"))
                off += 4
            res.append((dll, funcs))
        return res


def pe_checksum(data, checksum_off):
    """Standard PE image checksum (sum of 16-bit words with folding, plus file length)."""
    n = len(data)
    pad = data + (b"\0" if n & 1 else b"")
    total = 0
    words = struct.unpack("<%dH" % (len(pad) // 2), pad)
    skip = checksum_off // 2
    for i, w in enumerate(words):
        if i == skip or i == skip + 1:
            continue
        total += w
        total = (total & 0xFFFF) + (total >> 16)
    total = (total & 0xFFFF) + (total >> 16)
    return (total + n) & 0xFFFFFFFF


def sha256(data):
    return hashlib.sha256(data).hexdigest()


def build_patch(data, dll, func, expect_sha=None):
    if expect_sha is not None and sha256(data) != expect_sha.lower():
        raise PeError("input sha256 %s != expected %s" % (sha256(data), expect_sha.lower()))
    pe = Pe(data)
    if any(s["name"] == SECTION_NAME for s in pe.sections):
        raise PeError("already patched: section .rc627 exists")
    dll_b = dll.encode("ascii")
    func_b = func.encode("ascii")
    for name, _ in pe.imports():
        if name.lower() == dll.lower():
            raise PeError("already imports %s" % dll)
    if pe.dir(11)[0]:
        raise PeError("bound import directory present; refusing")
    if pe.dir(4)[0]:
        raise PeError("certificate directory present; refusing (signature would break)")
    # overlay check: file must end exactly at the last section's raw end
    raw_end = max(s["raw"] + s["rsize"] for s in pe.sections)
    if len(data) != raw_end:
        raise PeError("file has %d bytes of overlay after the last section" % (len(data) - raw_end))
    # header room
    new_hdr_off = pe.sec_table + 40 * pe.nsec
    first_raw = min(s["raw"] for s in pe.sections if s["rsize"])
    limit = min(pe.size_of_headers, first_raw)
    if new_hdr_off + 40 > limit:
        raise PeError("no room for another section header (need up to 0x%X, have 0x%X)" % (new_hdr_off + 40, limit))
    if data[new_hdr_off:new_hdr_off + 40] != b"\0" * 40:
        raise PeError("section header slot is not zero")

    descs = pe.import_descriptors()
    last = pe.sections[-1]
    if max(pe.sections, key=lambda s: s["va"]) is not last:
        raise PeError("last section by table order is not the highest RVA")
    new_va = align_up(last["va"] + max(last["vsize"], last["rsize"]), pe.sec_align)
    new_raw = align_up(len(data), pe.file_align)

    # section body layout
    n_desc = len(descs) + 2
    desc_off = 0
    desc_size = n_desc * 20
    ilt_off = align_up(desc_size, 4)
    iat_off = ilt_off + 8
    hn_off = iat_off + 8
    hn = struct.pack("<H", 0) + func_b + b"\0"
    if len(hn) & 1:
        hn += b"\0"
    dll_off = hn_off + len(hn)
    body_len = dll_off + len(dll_b) + 1
    body = bytearray(body_len)
    for i, ds in enumerate(descs):
        body[i * 20:(i + 1) * 20] = ds["raw"]
    new_desc = struct.pack("<IIIII", new_va + ilt_off, 0, 0, new_va + dll_off, new_va + iat_off)
    body[len(descs) * 20:(len(descs) + 1) * 20] = new_desc
    struct.pack_into("<I", body, ilt_off, new_va + hn_off)
    struct.pack_into("<I", body, iat_off, new_va + hn_off)
    body[hn_off:hn_off + len(hn)] = hn
    body[dll_off:dll_off + len(dll_b)] = dll_b
    raw_size = align_up(body_len, pe.file_align)
    body = bytes(body) + b"\0" * (raw_size - body_len)

    out = bytearray(data)
    out += b"\0" * (new_raw - len(out))
    out += body
    # section header
    struct.pack_into("<8sIIIIIIHHI", out, new_hdr_off, SECTION_NAME, body_len, new_va, raw_size, new_raw, 0, 0, 0, 0,
                     SECTION_CHARS)
    # COFF / optional header fields
    struct.pack_into("<H", out, pe.e + 6, pe.nsec + 1)
    soid = struct.unpack_from("<I", out, pe.opt + 8)[0]
    struct.pack_into("<I", out, pe.opt + 8, soid + raw_size)
    struct.pack_into("<I", out, pe.opt + 56, align_up(new_va + body_len, pe.sec_align))
    struct.pack_into("<II", out, pe.dd + 8, new_va + desc_off, desc_size)
    struct.pack_into("<I", out, pe.opt + 64, 0)
    struct.pack_into("<I", out, pe.opt + 64, pe_checksum(bytes(out), pe.opt + 64))
    return bytes(out)


# ---------------------------------------------------------------- verify

def verify(orig, patched, dll=None, func=None):
    """Return a list of problems (empty = pass) and a list of informational lines."""
    problems, info = [], []
    po, pp = Pe(orig), Pe(patched)
    if pp.nsec != po.nsec + 1:
        problems.append("section count %d -> %d (expected +1)" % (po.nsec, pp.nsec))
        return problems, info
    new = pp.sections[-1]
    if new["name"] != SECTION_NAME:
        problems.append("last section is %r, not .rc627" % new["name"])
    if new["chars"] != SECTION_CHARS:
        problems.append("new section characteristics 0x%X" % new["chars"])
    for i, s in enumerate(po.sections):
        if pp.sections[i] != s:
            problems.append("section header %d changed" % i)
    # byte-level diff of the original range
    allowed = [
        (po.e + 6, 2, "NumberOfSections"),
        (po.opt + 8, 4, "SizeOfInitializedData"),
        (po.opt + 56, 4, "SizeOfImage"),
        (po.opt + 64, 4, "CheckSum"),
        (po.dd + 8, 8, "DataDirectory[1] import"),
        (po.sec_table + 40 * po.nsec, 40, "new section header"),
    ]
    diffs = []
    i, n = 0, len(orig)
    while i < n:
        if orig[i] != patched[i]:
            j = i
            while j < n and orig[j] != patched[j]:
                j += 1
            diffs.append((i, j))
            i = j
        else:
            i += 1
    for a, b in diffs:
        for p in range(a, b):
            if not any(off <= p < off + sz for off, sz, _ in allowed):
                problems.append("unexpected difference at file offset 0x%X" % p)
                break
        else:
            continue
        break
    touched = set()
    for a, b in diffs:
        for off, sz, name in allowed:
            if a < off + sz and b > off:
                touched.add(name)
    info.append("changed header fields: " + ", ".join(sorted(touched)))
    # new data
    new_raw = new["raw"]
    if len(patched) != new_raw + new["rsize"]:
        problems.append("patched size 0x%X != new section end 0x%X" % (len(patched), new_raw + new["rsize"]))
    if new_raw < len(orig) or new_raw % pp.file_align:
        problems.append("new section raw offset 0x%X invalid" % new_raw)
    if any(patched[len(orig):new_raw]):
        problems.append("padding between old end and new section is not zero")
    if new["va"] % pp.sec_align or new["va"] < po.sections[-1]["va"] + po.sections[-1]["vsize"]:
        problems.append("new section VA 0x%X invalid" % new["va"])
    if pp.size_of_image != align_up(new["va"] + new["vsize"], pp.sec_align):
        problems.append("SizeOfImage 0x%X inconsistent" % pp.size_of_image)
    # unchanged header values
    if pp.image_base != po.image_base or pp.sec_align != po.sec_align or pp.file_align != po.file_align:
        problems.append("image base/alignment changed")
    if pp.dir(12) != po.dir(12):
        problems.append("IAT directory [12] changed")
    for i in range(16):
        if i != 1 and pp.dir(i) != po.dir(i):
            problems.append("data directory %d changed" % i)
    if pe_checksum(patched, pp.opt + 64) != struct.unpack_from("<I", patched, pp.opt + 64)[0]:
        problems.append("CheckSum field does not match recomputed value")
    # imports: old table preserved + exactly one new at the end
    od, nd = po.import_descriptors(), pp.import_descriptors()
    if len(nd) != len(od) + 1:
        problems.append("descriptor count %d -> %d" % (len(od), len(nd)))
    else:
        for k, (a, b) in enumerate(zip(od, nd)):
            if a["raw"] != b["raw"]:
                problems.append("descriptor %d changed" % k)
        imp = pp.imports()
        if imp[:-1] != po.imports():
            problems.append("existing import names/functions changed")
        nl = imp[-1]
        info.append("new import: %s -> %s" % (nl[0], nl[1]))
        if dll and nl[0] != dll:
            problems.append("new import dll %s != %s" % (nl[0], dll))
        if func and nl[1] != [func]:
            problems.append("new import funcs %s != [%s]" % (nl[1], func))
        # the new descriptor and its IAT/ILT must be inside .rc627
        n = nd[-1]
        for fld in ("oft", "name", "ft"):
            if not (new["va"] <= n[fld] < new["va"] + new["vsize"]):
                problems.append("new descriptor %s outside .rc627" % fld)
        # existing IAT slots must lie outside .rc627 (addresses unchanged)
        for k, ds in enumerate(nd[:-1]):
            if new["va"] <= ds["ft"] < new["va"] + new["vsize"]:
                problems.append("descriptor %d IAT inside .rc627" % k)
    info.append("diff ranges in original area: " + ", ".join("0x%X-0x%X" % r for r in diffs))
    return problems, info


def main(argv):
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("--verify", action="store_true", help="verify <orig> <patched> instead of patching")
    ap.add_argument("inp")
    ap.add_argument("out")
    ap.add_argument("--dll")
    ap.add_argument("--func")
    ap.add_argument("--expect-sha256")
    ap.add_argument("--force-overwrite-output", action="store_true")
    a = ap.parse_args(argv)
    try:
        if a.verify:
            problems, info = verify(open(a.inp, "rb").read(), open(a.out, "rb").read(), a.dll, a.func)
            for l in info:
                print("  " + l)
            if problems:
                for p in problems:
                    print("FAIL: " + p)
                return 1
            print("verify OK")
            return 0
        if not a.dll or not a.func:
            ap.error("--dll and --func are required")
        if os.path.abspath(a.inp).lower() == os.path.abspath(a.out).lower():
            raise PeError("output path equals input path")
        if os.path.exists(a.out) and not a.force_overwrite_output:
            raise PeError("output exists: %s" % a.out)
        data = open(a.inp, "rb").read()
        out = build_patch(data, a.dll, a.func, a.expect_sha256)
        problems, _ = verify(data, out, a.dll, a.func)
        if problems:
            raise PeError("self-verify failed: " + "; ".join(problems))
        os.makedirs(os.path.dirname(os.path.abspath(a.out)), exist_ok=True)
        with open(a.out, "wb") as f:
            f.write(out)
        print("wrote %s (%d bytes) sha256 %s" % (a.out, len(out), sha256(out)))
        return 0
    except PeError as e:
        print("ERROR: %s" % e, file=sys.stderr)
        return 2


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))

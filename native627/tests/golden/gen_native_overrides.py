"""Generates cases_native.tsv: golden cases where the native codec deliberately differs from the JS prototype.

cases.tsv is the output of login627-codec.js (unmodified) and stays that way. codec_tests.exe reads this file with
--override: a line with the same (fn, case) as a line of cases.tsv replaces that expectation, any other line is an
additional case. Same line format: fn, case, inputHex, status, payload (tab separated).

Current difference (reanalysis N04, 2026-11-25): PqNewCharacter with a non-zero value in the 627-only equipment
slots 42..47. JS: Unsupported627Packet (request dropped). Native: accepted, the 580 body is the input without its
last 24 bytes (the first 42 slots unchanged, the 6 new ones discarded).

Run:  py -3 gen_native_overrides.py     (reads cases.tsv, writes cases_native.tsv next to this script)
"""
import struct
from pathlib import Path

HERE = Path(__file__).resolve().parent
JS_UNSUPPORTED = "627-exclusive starter equipment requires server persistence"


def u32(n):
    return struct.pack("<I", n & 0xFFFFFFFF)


def wstr(s):
    b = s.encode("utf-16-le")
    return u32(len(b) // 2) + b


def seq(n, start):
    return bytes((start + i) & 0xFF for i in range(n))


def newchar(n1, n2, n3, ext):
    # same shape as gen_golden.js: wstr, wstr, 3 bytes, wstr, 5 bytes, 42 x u32, then the 6 x u32 of 627
    return wstr(n1) + wstr(n2) + seq(3, 10) + wstr(n3) + seq(5, 20) + seq(42 * 4, 30) + ext


def main():
    lines = []
    replaced = 0
    for line in (HERE / "cases.tsv").read_text(encoding="utf-8").splitlines():
        fn, name, input_hex, status, payload = line.split("\t", 4)
        if fn != "newchar" or status != "unsupported":
            continue
        if payload != JS_UNSUPPORTED:
            raise SystemExit(f"unexpected unsupported newchar case {name}: {payload}")
        body = bytes.fromhex(input_hex)
        lines.append("\t".join([fn, name, input_hex, "ok", body[:-24].hex()]))
        replaced += 1
    if replaced != 2:
        raise SystemExit(f"expected the 2 JS 'unsupported' newchar cases (ext-first/last-nonzero), found {replaced}")
    extra = {
        "native:ext-all-nonzero": newchar("Racer", "Nick", "Third", b"".join(u32(0x1000 + i) for i in range(6))),
        "native:ext-each-ff": newchar("a", "b", "c", b"\xff" * 24),
        "native:ext-driver-only": newchar("레이서", "별명", "세번째", u32(0) * 3 + u32(1000000) + u32(0) * 2),
    }
    for name, body in extra.items():
        lines.append("\t".join(["newchar", name, body.hex(), "ok", body[:-24].hex()]))
    # still malformed with non-zero content: the length rule comes first
    short = newchar("a", "b", "c", b"\x01" * 20)
    lines.append("\t".join(["newchar", "native:ext-short-nonzero", short.hex(), "error",
                            "unexpected 627 character equipment length"]))
    (HERE / "cases_native.tsv").write_text("\n".join(lines) + "\n", encoding="utf-8", newline="\n")
    print(f"{len(lines)} native cases written ({replaced} replace a JS expectation)")


if __name__ == "__main__":
    main()

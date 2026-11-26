"""Static check of every address rc627gs touches: bytes in src\\gs\\hook_table*.h == bytes in patched\\GameServer.exe.

usage: py -3 tools\\check_hooks.py [path\\to\\GameServer.exe]    (default: patched\\GameServer.exe next to this tool)

Parses the RC627_HOOK / RC627_EXPECT lines of every src\\gs\\hook_table*.h (one table per area, one macro per line).
Checks, in this order:
  1. the tables parse, no id is defined twice (also not in two tables), hooks do not overlap each other
  2. every site's expected bytes equal the bytes of the file at that virtual address
  3. detour sites (RC627_HOOK) have at least 5 bytes and stay inside one section
  4. every macro that the sources use exists in a table and every table entry is used by a source file; every
     RC627_EXPECT that is exactly `E8 rel32` calls an address that is itself a site (so the callee is byte-checked)
  5. when the capstone module can be imported: every detour's displaced bytes decode to whole instructions that end
     exactly at the end of the listed bytes, with no relative branch/call and no return among them. Without capstone
     this step is skipped with a message (the build's `py -3` has none); run the tool with an interpreter that has
     it after every change of the table (the pe-review venv under DEV\\TOOLS has capstone)
Exit code 0 only when everything passes.
"""
import re
import sys
from pathlib import Path

HERE = Path(__file__).resolve().parent
ROOT = HERE.parent
sys.path.insert(0, str(HERE))
from peview import PeView  # noqa: E402

TABLES = sorted((ROOT / "src" / "gs").glob("hook_table*.h"))
LINE = re.compile(r"^RC627_(HOOK|EXPECT)\(\s*(\w+)\s*,\s*(0x[0-9A-Fa-f]+)\s*,\s*((?:0x[0-9A-Fa-f]{2}\s*,?\s*)+)\)\s*(?://.*)?$")


def parse():
    sites = []
    if not TABLES:
        raise SystemExit("no src\\gs\\hook_table*.h found")
    for table in TABLES:
        for number, line in enumerate(table.read_text(encoding="utf-8").splitlines(), 1):
            stripped = line.strip()
            if not stripped.startswith(("RC627_HOOK(", "RC627_EXPECT(")):
                continue
            m = LINE.match(stripped)
            if not m:
                raise SystemExit(f"{table.name}:{number}: cannot parse: {stripped}")
            kind, name, addr, raw = m.groups()
            data = bytes(int(x, 16) for x in re.findall(r"0x([0-9A-Fa-f]{2})", raw))
            sites.append((kind, name, int(addr, 16), data, f"{table.name}:{number}"))
    return sites


def decode_check(sites, problems):
    """Step 5. Returns the number of detours decoded, or None when capstone is not available."""
    try:
        import capstone
    except ImportError:
        return None
    md = capstone.Cs(capstone.CS_ARCH_X86, capstone.CS_MODE_32)
    md.detail = True
    relative = {capstone.CS_GRP_JUMP, capstone.CS_GRP_CALL, capstone.CS_GRP_RET, capstone.CS_GRP_IRET}
    count = 0
    for kind, name, addr, data, _ in sites:
        if kind != "HOOK":
            continue
        count += 1
        end = 0
        for ins in md.disasm(data, addr):
            end = ins.address - addr + ins.size
            if relative & set(ins.groups):
                problems.append(f"{name} @0x{addr:08X}: displaced bytes contain '{ins.mnemonic} {ins.op_str}'")
        if end != len(data):
            problems.append(f"{name} @0x{addr:08X}: {len(data)} displaced bytes do not end on an instruction "
                            f"boundary (decoded {end})")
    return count


def main():
    exe = Path(sys.argv[1]) if len(sys.argv) > 1 else ROOT / "patched" / "GameServer.exe"
    pe = PeView(exe)
    sites = parse()
    problems = []
    names, spans = set(), []
    for kind, name, addr, data, line in sites:
        if name in names:
            problems.append(f"{name}: defined twice")
        names.add(name)
        try:
            have = pe.read(addr, len(data))
        except ValueError as error:
            problems.append(f"{name} @0x{addr:08X}: {error}")
            continue
        if have != data:
            problems.append(f"{name} @0x{addr:08X}: table {data.hex(' ')} != file {have.hex(' ')}")
        if kind == "HOOK":
            if len(data) < 5:
                problems.append(f"{name}: detour needs >= 5 bytes, has {len(data)}")
            first, last = pe.offset(addr), pe.offset(addr + len(data) - 1)
            if first is None or last is None or last - first != len(data) - 1:
                problems.append(f"{name} @0x{addr:08X}: bytes cross a section boundary")
            spans.append((addr, addr + len(data), name))
    by_name = {s[1]: s for s in sites}
    # call sites: an expectation of exactly `E8 rel32` must call a listed site; the known pairs are checked by name
    by_addr = {s[2]: s[1] for s in sites}
    call_targets = {}
    for kind, name, addr, data, _ in sites:
        if kind == "EXPECT" and len(data) == 5 and data[0] == 0xE8:
            target = (addr + 5 + int.from_bytes(data[1:5], "little", signed=True)) & 0xFFFFFFFF
            call_targets[name] = target
            if target not in by_addr:
                problems.append(f"{name} @0x{addr:08X} calls 0x{target:08X}, which is not a site of any table")
    for call, callee in (("kOpcodeCall", "kOpcodeLookup"), ("kPerfStatsCall", "kPerfStatsRead"),
                         ("kInitCall", "kAcceptStart"), ("kPartyNpcElementCall", "kPartyNpcElementWrite")):
        if call in by_name and (callee not in by_name or call_targets.get(call) != by_name[callee][2]):
            problems.append(f"{call} is not a call to {callee}")
    if "kLoginSlot" in by_name and "kKrLogin" in by_name:
        if int.from_bytes(by_name["kLoginSlot"][3], "little") != by_name["kKrLogin"][2]:
            problems.append("kLoginSlot does not hold kKrLogin")
    spans.sort()
    for (a0, a1, n0), (b0, b1, n1) in zip(spans, spans[1:]):
        if b0 < a1:
            problems.append(f"{n0} and {n1} overlap")
    source = "\n".join(p.read_text(encoding="utf-8") for p in (ROOT / "src" / "gs").glob("*.cpp"))
    for _, name, addr, _, line in sites:
        if not re.search(rf"\b{name}\b", source):
            problems.append(f"{name} ({line}) is not used by any src\\gs\\*.cpp")
    # identifiers used as a site: detour(kX, ...), expect(kX), kX.addr
    used_sites = set(re.findall(r"\b(?:detour|expect)\(\s*(k\w+)", source)) | set(re.findall(r"\b(k\w+)\.addr\b", source))
    for used in sorted(used_sites - names):
        problems.append(f"{used} is used as a site by a source file but not defined in the table")
    hooks = sum(1 for s in sites if s[0] == "HOOK")
    print(f"check_hooks: {len(TABLES)} tables, {len(sites)} sites ({hooks} detours, {len(sites) - hooks} expectations) "
          f"vs {exe.name}")
    decoded = decode_check(sites, problems)
    if decoded is None:
        print("check_hooks: instruction decode skipped (no capstone module in this interpreter)")
    else:
        print(f"check_hooks: {decoded} detour prologues decode to whole, position independent instructions")
    if problems:
        for p in problems:
            print("  FAIL", p)
        return 1
    print("check_hooks: all expected bytes match the file")
    return 0


if __name__ == "__main__":
    sys.exit(main())

"""Static check of every address rc627ra touches: bytes in src\\ra\\hook_table_ra.h == bytes in RaceAgent.exe.

usage: python tools\\check_hooks_ra.py [--require-decode] [path\\to\\RaceAgent.exe ...]
Default files: backup-original\\Agent\\Race\\RaceAgent.exe (the original) and, when it exists,
patched\\RaceAgent.exe (the import-patched copy the DLL is loaded into).

Parses the RC627_HOOK / RC627_EXPECT lines of the table (one macro per line). Checks, in this order:
  1. the table parses, no name or address is listed twice, detours do not overlap each other or a checked site
  2. every site's expected bytes equal the bytes of each file at that virtual address
  3. detour sites (RC627_HOOK) have at least 5 bytes and stay inside one section
  4. relations between sites: each listed call site is `E8 rel32` to the listed function, each listed vtable slot
     holds the listed function, the constructor stores the client vtable the sources compare against
  5. every table entry is used by a src\\ra\\*.cpp file and every site a source uses exists in the table
  6. with the capstone module: every detour's displaced bytes decode to whole instructions that end exactly at the
     end of the listed bytes, with no relative branch/call and no return among them. Without capstone this step is
     skipped with a message, or fails when --require-decode is given (build_ra.cmd test gives it).
Exit code 0 only when everything passes.
"""
import re
import sys
from pathlib import Path

HERE = Path(__file__).resolve().parent
ROOT = HERE.parent
sys.path.insert(0, str(HERE))
from peview import PeView  # noqa: E402

TABLE = ROOT / "src" / "ra" / "hook_table_ra.h"
SOURCES = ROOT / "src" / "ra"
LINE = re.compile(r"^RC627_(HOOK|EXPECT)\(\s*(\w+)\s*,\s*(0x[0-9A-Fa-f]+)\s*,\s*((?:0x[0-9A-Fa-f]{2}\s*,?\s*)+)\)\s*(?://.*)?$")

# (call site, function it must call)
CALLS = [("kSerializeLoopWriteCall", 0x4295C0), ("kResultRecordCall", "kResultRecordWrite"),
         ("kMemberTailCall", "kMemberTailWrite"), ("kNpcJobListCall", "kNpcJobListWrite"),
         # 0.2.0
         ("kRoomTableInitCall", "kRoomTableInit"), ("kStoreResultCall", "kSmartAssign"),
         ("kFinalizeAllCall", "kFinalizeAll"), ("kRewardBaseCall", "kRewardBase"), ("kCardTimerCall", "kTimerSet"),
         ("kCheckpointCall", "kCheckpointValidate"), ("kPveRankSendCall", "kRoomBroadcast"),
         # 0.3.0
         ("kGoalInCall", "kCheckpointValidate")]
# call sites that must lie inside endRaceGame 0x4426B0 (10079 bytes) / the PqRaceCheckPoint handler 0x4461F0
RANGES = [("kStoreResultCall", 0x4426B0, 0x275F), ("kFinalizeAllCall", 0x4426B0, 0x275F),
          ("kRewardBaseCall", 0x4426B0, 0x275F), ("kCardTimerCall", 0x4426B0, 0x275F),
          ("kMatchFlagRead", 0x4426B0, 0x275F), ("kVictoryVtblStore", 0x4426B0, 0x275F),
          ("kResultVtblStore", 0x4426B0, 0x275F), ("kCheckpointCall", 0x4461F0, 0xA70),
          ("kPveRankSendCall", 0x45FA30, 0x32A), ("kFinalizeAllChoiceFlag", 0x443DE0, 0x128),
          # 0.3.0: the PqRaceGoalIn handler 0x446C60 (3103 bytes), the validation 0x4458B0, the OcParamMovCar reader
          ("kGoalInCall", 0x446C60, 0xC1F), ("kGoalInLapRead", 0x446C60, 0xC1F),
          ("kValidateLapRule", 0x4458B0, 0x7E1), ("kMovCarNextRecord", 0x4F1830, 0x1DC)]
# (site, offset of a little-endian dword inside its bytes, source file, constant that must equal it)
IMMEDIATES = [("kVictoryVtblStore", 2, "room.h", "kVictoryInfoVtbl"), ("kResultVtblStore", 2, "room.h", "kRaceResultVtbl"),
              ("kRegistrarStub", 1, "reg.cpp", "kRegistrar"), ("kRoomTableInit", 12, "reg.cpp", "kRaceHandlerTable")]
# (site, replacement bytes written by h_ops.cpp)
PATCHES = {"kFileWriteTrap1": "75 01 cc", "kFileWriteTrap2": "74 01 cc",
           "kSetSystemTime1": "ff 15 2c d0 78 00", "kSetSystemTime2": "ff 15 2c d0 78 00"}
# (site holding a little-endian pointer, what it must point to)
SLOTS = [("kMatchFeeSlot", "kMatchFeeWrite"), ("kDestinationSlot", "kDestinationWrite"),
         ("kClientConnOnPacketSlot", 0x4179A0), ("kDestinationReadSlot", "kDestinationRead")]
# (vtable constant in src\ra\wire.h, slot site, slot index)
VTABLES = [("kMatchFeeVtbl", "kMatchFeeSlot", 2), ("kDestinationVtbl", "kDestinationSlot", 2),
           ("kClientConnVtbl", "kClientConnOnPacketSlot", 12), ("kDestinationVtbl", "kDestinationReadSlot", 1)]
# call sites that must lie inside the function that starts at the named site (start, call, upper bound of its length)
INSIDE = [("kSerializeLoop", "kSerializeLoopWriteCall", 0x4C0), ("kMemberWrite", "kMemberTailCall", 0xCC),
          # 0.4.0: the receive loop (0x7EC bytes) and the DestinationItem reader
          ("kReceiveLoop", "kRecvMismatchTail", 0x7EC), ("kReceiveLoop", "kRecvRearm", 0x7EC),
          ("kReceiveLoop", "kRecvBigBufferFree", 0x7EC), ("kReceiveLoop", "kReceiveLoopEnd", 0x7EC),
          ("kDestinationRead", "kDestinationReadEnd", 0x178)]
# receive loop: (loop, tail, re-arm point, release) - fixed offsets of the shared transport code, the tail's call
RECEIVE = ("kReceiveLoop", "kRecvMismatchTail", "kRecvRearm", "kReleasePacket")


def check_receive(by_name, problems):
    loop, tail, rearm, release = RECEIVE
    if any(n not in by_name for n in RECEIVE):
        problems.append("receive relation: site missing from the table")
        return
    data = by_name[tail][3]
    if by_name[tail][2] != by_name[loop][2] + 0x642 or by_name[rearm][2] != by_name[loop][2] + 0x7C3:
        problems.append("the receive loop's tail / re-arm point are not at +0x642 / +0x7C3")
    if len(data) != 31 or data[:6] != bytes.fromhex("837dfc007414") or data[21] != 0xE8 or data[26] != 0xE9:
        problems.append(f"{tail} is not `cmp [ebp-4],0 / jz +14h / ... / call / jmp`")
    elif by_name[tail][2] + 26 + int.from_bytes(data[22:26], "little", signed=True) != by_name[release][2]:
        problems.append(f"{tail} does not call {release}")


def parse():
    sites = []
    for number, line in enumerate(TABLE.read_text(encoding="utf-8").splitlines(), 1):
        stripped = line.strip()
        if not stripped.startswith(("RC627_HOOK(", "RC627_EXPECT(")):
            continue
        m = LINE.match(stripped)
        if not m:
            raise SystemExit(f"{TABLE.name}:{number}: cannot parse: {stripped}")
        kind, name, addr, raw = m.groups()
        data = bytes(int(x, 16) for x in re.findall(r"0x([0-9A-Fa-f]{2})", raw))
        sites.append((kind, name, int(addr, 16), data, number))
    return sites


def decode_check(sites, problems):
    """Step 6. Returns the number of detours decoded, or None when capstone is not available."""
    try:
        import capstone
    except ImportError:
        return None
    md = capstone.Cs(capstone.CS_ARCH_X86, capstone.CS_MODE_32)
    md.detail = True
    relative = {capstone.CS_GRP_JUMP, capstone.CS_GRP_CALL, capstone.CS_GRP_RET, capstone.CS_GRP_IRET,
                capstone.CS_GRP_BRANCH_RELATIVE}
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


def resolve(by_name, what):
    return by_name[what][2] if isinstance(what, str) else what


def check_file(exe, sites, problems):
    pe = PeView(exe)
    tag = exe.parent.name + "\\" + exe.name
    for kind, name, addr, data, _ in sites:
        try:
            have = pe.read(addr, len(data))
        except ValueError as error:
            problems.append(f"[{tag}] {name} @0x{addr:08X}: {error}")
            continue
        if have != data:
            problems.append(f"[{tag}] {name} @0x{addr:08X}: table {data.hex(' ')} != file {have.hex(' ')}")
        if kind == "HOOK":
            first, last = pe.offset(addr), pe.offset(addr + len(data) - 1)
            if first is None or last is None or last - first != len(data) - 1:
                problems.append(f"[{tag}] {name} @0x{addr:08X}: bytes cross a section boundary")
    return tag


def main():
    args = sys.argv[1:]
    require_decode = "--require-decode" in args
    files = [Path(a) for a in args if not a.startswith("--")]
    if not files:
        files = [ROOT / "backup-original" / "Agent" / "Race" / "RaceAgent.exe"]
        patched = ROOT / "patched" / "RaceAgent.exe"
        if patched.exists():
            files.append(patched)
    sites = parse()
    problems = []
    by_name, spans, addresses = {}, [], {}
    for site in sites:
        kind, name, addr, data, line = site
        if name in by_name:
            problems.append(f"{name}: defined twice")
        by_name[name] = site
        if addr in addresses:
            problems.append(f"{name} and {addresses[addr]} list the same address 0x{addr:08X}")
        addresses[addr] = name
        if kind == "HOOK" and len(data) < 5:
            problems.append(f"{name}: detour needs >= 5 bytes, has {len(data)}")
        spans.append((addr, addr + len(data), name, kind))
    spans.sort()
    for (a0, a1, n0, k0), (b0, b1, n1, k1) in zip(spans, spans[1:]):
        if b0 < a1 and "HOOK" in (k0, k1):
            problems.append(f"{n0} and {n1} overlap")

    tags = [check_file(exe, sites, problems) for exe in files]

    for call, target in CALLS:
        if call not in by_name or (isinstance(target, str) and target not in by_name):
            problems.append(f"relation {call} -> {target}: site missing from the table")
            continue
        _, _, addr, data, _ = by_name[call]
        rel = int.from_bytes(data[1:5], "little", signed=True)
        if data[0] != 0xE8 or len(data) != 5 or addr + 5 + rel != resolve(by_name, target):
            problems.append(f"{call} is not `call 0x{resolve(by_name, target):08X}`")
    for slot, target in SLOTS:
        if slot not in by_name or (isinstance(target, str) and target not in by_name):
            problems.append(f"relation {slot} -> {target}: site missing from the table")
            continue
        if int.from_bytes(by_name[slot][3], "little") != resolve(by_name, target):
            problems.append(f"{slot} does not hold 0x{resolve(by_name, target):08X}")
    for start, call, length in INSIDE:
        if start in by_name and call in by_name:
            if not by_name[start][2] < by_name[call][2] < by_name[start][2] + length:
                problems.append(f"{call} is not inside the function at {start}")
    check_receive(by_name, problems)
    for name, start, length in RANGES:
        if name not in by_name:
            problems.append(f"range relation {name}: site missing from the table")
        elif not start <= by_name[name][2] < start + length:
            problems.append(f"{name} is not inside the function at 0x{start:08X}")
    for name, offset, source_name, constant in IMMEDIATES:
        text = (SOURCES / source_name).read_text(encoding="utf-8")
        m = re.search(rf"const uintptr_t {constant} = (0x[0-9A-Fa-f]+);", text)
        if name not in by_name or not m:
            problems.append(f"immediate relation {name} / {constant} ({source_name}): site or constant missing")
        elif int.from_bytes(by_name[name][3][offset:offset + 4], "little") != int(m.group(1), 16):
            problems.append(f"{name} does not hold {constant} = {m.group(1)} at byte {offset}")
    if "kRegistrarStub" in by_name and "kRegisterClass" in by_name:
        _, _, addr, data, _ = by_name["kRegistrarStub"]
        rel = int.from_bytes(data[6:10], "little", signed=True)
        if data[0] != 0xB9 or data[5] != 0xE8 or addr + 10 + rel != by_name["kRegisterClass"][2]:
            problems.append("kRegistrarStub is not `mov ecx, imm32 / call kRegisterClass`")
    for name, want in PATCHES.items():
        if name not in by_name or by_name[name][3].hex(" ") != want:
            problems.append(f"{name}: the bytes h_ops.cpp replaces are not {want}")
    wire = (SOURCES / "wire.h").read_text(encoding="utf-8")
    constants = {m.group(1): int(m.group(2), 16)
                 for m in re.finditer(r"const uintptr_t (k\w+Vtbl) = (0x[0-9A-Fa-f]+);", wire)}
    for constant, slot, index in VTABLES:
        if constant not in constants:
            problems.append(f"{constant} is not defined in src\\ra\\wire.h")
        elif slot in by_name and constants[constant] + 4 * index != by_name[slot][2]:
            problems.append(f"{constant} + 4*{index} is not the address of {slot}")
    if "kClientConnCtorVtbl" in by_name and "kClientConnVtbl" in constants:
        data = by_name["kClientConnCtorVtbl"][3]
        if data[:2] != b"\xC7\x00" or int.from_bytes(data[2:6], "little") != constants["kClientConnVtbl"]:
            problems.append("kClientConnCtorVtbl is not `mov dword ptr [eax], kClientConnVtbl`")

    source = "\n".join(p.read_text(encoding="utf-8") for p in SOURCES.glob("*.cpp"))
    for _, name, addr, _, line in sites:
        if not re.search(rf"\b{name}\b", source):
            problems.append(f"{name} (table line {line}) is not used by any src\\ra\\*.cpp")
    used_sites = (set(re.findall(r"\b(?:detour|expect|replace_call)\(\s*(k\w+)", source))
                  | set(re.findall(r"\breplace_call\(\s*k\w+\s*,\s*(k\w+)", source))
                  | set(re.findall(r"\b(k\w+)\.addr\b", source)))
    for used in sorted(used_sites - set(by_name)):
        problems.append(f"{used} is used as a site by a source file but not defined in the table")

    hooks = sum(1 for s in sites if s[0] == "HOOK")
    print(f"check_hooks_ra: {len(sites)} sites ({hooks} detours, {len(sites) - hooks} expectations) vs "
          + ", ".join(tags))
    decoded = decode_check(sites, problems)
    if decoded is None:
        print("check_hooks_ra: instruction decode skipped (no capstone module in this interpreter)")
        if require_decode:
            problems.append("--require-decode: capstone is not available, the prologues were not decoded")
    else:
        print(f"check_hooks_ra: {decoded} detour prologues decode to whole, position independent instructions")
    if problems:
        for p in problems:
            print("  FAIL", p)
        return 1
    print("check_hooks_ra: all expected bytes match, call sites and vtable slots are consistent")
    return 0


if __name__ == "__main__":
    sys.exit(main())

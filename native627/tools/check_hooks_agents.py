"""Static check of every address rc627ta / rc627ma / rc627ca / rc627cs touch.

usage: python tools\\check_hooks_agents.py [--require-decode] [ta ma ca cs]

For each module the table src\\<m>\\hook_table_<m>.h (RC627_HOOK / RC627_EXPECT lines, one macro per line) is compared
with backup-original\\...\\<Exe> (the original) and patched\\<Exe> (the import-patched copy the DLL is loaded into).
Checks, in this order:
  1. the table parses, no name or address is listed twice, detours do not overlap each other or a checked site
  2. both files have the sha256 recorded in patched\\hashes.json; the patched file imports rc627<m>.dll!rc627_anchor
  3. every site's expected bytes equal the bytes of each file at that virtual address
  4. detour sites (RC627_HOOK) have at least 5 bytes and stay inside one section
  5. relations between sites: call sites are `E8 rel32` to the listed function, vtable slots hold the listed function,
     (ma, round 20) the nine listed calls of the content flag reader are all there are, each loads the content store's
     map and pushes one of the two key strings, which are the keys of src\\ma\\guild_keys.h,
     (ma, round 21) the PrImproveSkill writer is referenced by its vtable slot only, its body reads the object's
     +14h / +16h and nothing else, every store into the reply's result byte in the handler is listed and writes a
     580 value of src\\gs\\wire_skillresult.h,
     the vtable constants of the table agree with the slot addresses and with the constructor's immediate, sites that
     must lie inside a function do, the SetSystemTime call sites go through the import slot that the import table
     names kernel32!SetSystemTime, the trap sites are `jcc +1 / int3`
  6. every table entry is used by a source file of the module
  7. with the capstone module: every detour's displaced bytes decode to whole instructions that end exactly at the
     end of the listed bytes, with no relative branch/call and no return among them. Without capstone this step is
     skipped with a message, or fails when --require-decode is given (build_agents.cmd test gives it).
Exit code 0 only when everything passes for every module.
"""
import hashlib
import json
import re
import struct
import sys
from pathlib import Path

HERE = Path(__file__).resolve().parent
ROOT = HERE.parent
sys.path.insert(0, str(HERE))
from peview import PeView  # noqa: E402

LINE = re.compile(r"^RC627_(HOOK|EXPECT)\(\s*(\w+)\s*,\s*(0x[0-9A-Fa-f]+)\s*,\s*((?:0x[0-9A-Fa-f]{2}\s*,?\s*)+)\)\s*(?://.*)?$")

CONN = {  # shared by ta / ma / ca: relations of the connection context and the DestinationItem writer
    "inside": [("kSerializeLoop", "kSerializeLoopWriteCall", 0x4C1), ("kSerializeLoop", "kSerializeLoopEnd", 0x4C1),
               ("kDestinationWrite", "kDestinationEnd", 0x130),
               # receive loop (0x7EC bytes, the same code in every server EXE) and the DestinationItem reader
               ("kReceiveLoop", "kRecvMismatchTail", 0x7EC), ("kReceiveLoop", "kRecvRearm", 0x7EC),
               ("kReceiveLoop", "kRecvBigBufferFree", 0x7EC), ("kReceiveLoop", "kReceiveLoopEnd", 0x7EC),
               ("kDestinationRead", "kDestinationReadEnd", 0x178)],
    "slots": [("kDestinationSlot", "kDestinationWrite"), ("kDestinationReadSlot", "kDestinationRead")],
    "vtables": [("kClientConnVtbl", "kClientConnOnPacketSlot", 12), ("kDestinationVtbl", "kDestinationSlot", 2),
                ("kDestinationVtbl", "kDestinationReadSlot", 1)],
    "system_time": ["kSetSystemTime1", "kSetSystemTime2", "kSetSystemTime3"],
    "traps": [("kFileWriteTrap1", 0x75), ("kFileWriteTrap2", 0x74)],
}
MODULES = {
    "ta": dict(exe="TrafficAgent", folder=("Agent", "Traffic"),
               calls=[("kSerializeLoopWriteCall", 0x40ED80), ("kNpcEntryCall", "kNpcEntryWrite"),
                      ("kNpcJobListCall", "kNpcJobListWrite")],
               slots=CONN["slots"] + [("kClientConnOnPacketSlot", 0x46C680)],
               inside=CONN["inside"] + [("kNpcEntryWrite", "kNpcJobListCall", 0x190), ("kNpcEntryWrite", "kNpcJobListArgs", 0x190),
                                        ("kMovCarRead", "kMovCarIndex", 0x1DC), ("kMovCarRead", "kMovCarSlotAddress", 0x1DC),
                                        ("kMovCarRead", "kMovCarExit", 0x1DC), ("kCarRead", "kCarRunZero", 0x377),
                                        ("kCarRead", "kCarRunZeroStore", 0x377), ("kCarRead", "kCarRunValue", 0x377),
                                        ("kCarRead", "kCarRunValueStore", 0x377), ("kCarRead", "kCarRunExit", 0x377)],
               adjacent=[("kNpcJobListArgs", "kNpcJobListCall"), ("kMovCarIndex", "kMovCarSlotAddress"),
                         ("kCarRunZero", "kCarRunZeroStore")],
               vtables=CONN["vtables"], system_time=CONN["system_time"], traps=CONN["traps"], extra_sources=[]),
    "ma": dict(exe="MessengerAgent", folder=("Agent", "Messenger"),
               calls=[("kSerializeLoopWriteCall", 0x4139B0), ("kCheatCodeEnd", "kReleasePacket"),
                      ("kNotifyConnectGuildCall", 0x4A0360), ("kContentFlagFind", 0x471D00),
                      ("kImproveCodeFromGuild", 0x495A80)],
               slots=CONN["slots"] + [("kClientConnOnPacketSlot", 0x474D30), ("kClientConnOnPacketSlot", "kOnPacket"),
                                      ("kImproveWriteSlot", "kImproveWrite")],
               inside=CONN["inside"] + [("kCheatCode", "kCheatCodeEnd", 0x1DC0),
                                        # round 18: receive gate, login job handler, PqNotifyConnect handler
                                        ("kOnPacket", "kLoginGate", 0xAA), ("kOnPacket", "kLoginGateOpcode", 0xAA),
                                        ("kLoginJobOk", "kLoginJobOkSetFlag", 0xC09), ("kLoginJobOk", "kLoginJobOkEnd", 0xC09),
                                        ("kNotifyConnect", "kNotifyConnectCid", 0x2EB),
                                        ("kNotifyConnect", "kNotifyConnectGuildCall", 0x2EB),
                                        ("kNotifyConnect", "kNotifyConnectNullPacket", 0x2EB),
                                        ("kNotifyConnect", "kNotifyConnectEnd", 0x2EB),
                                        # round 20: content flag reader, PcUpdateContentsSetting handler
                                        ("kContentFlag", "kContentFlagFind", 0x106), ("kContentFlag", "kContentFlagEnd", 0x106),
                                        ("kContentHandler", "kContentHandlerStore", 0x7C),
                                        ("kContentHandler", "kContentHandlerEnd", 0x7C)],
               adjacent=[("kImproveWrite", "kImproveWriteBody")],
               vtables=CONN["vtables"] + [("kPrImproveSkillVtbl", "kImproveWriteSlot", 2)],
               system_time=CONN["system_time"], traps=CONN["traps"], extra_sources=[]),
    "ca": dict(exe="ChatAgent", folder=("Agent", "Chat"),
               calls=[("kSerializeLoopWriteCall", 0x40ABC0)],
               slots=CONN["slots"] + [("kClientConnOnPacketSlot", 0x43D9A0)],
               inside=CONN["inside"], adjacent=[], vtables=CONN["vtables"], system_time=CONN["system_time"],
               traps=CONN["traps"], extra_sources=[]),
    "cs": dict(exe="CenterServer", folder=("CenterServer",), calls=[], slots=[],
               inside=[("kFileWrite", "kFileWriteTrap1", 0x60), ("kFileWrite", "kFileWriteTrap2", 0x60)], adjacent=[],
               vtables=[], system_time=[], traps=CONN["traps"], extra_sources=[]),
}


def parse(table):
    sites = []
    for number, line in enumerate(table.read_text(encoding="utf-8").splitlines(), 1):
        stripped = line.strip()
        if not stripped.startswith(("RC627_HOOK(", "RC627_EXPECT(")):
            continue
        m = LINE.match(stripped)
        if not m:
            raise SystemExit(f"{table.name}:{number}: cannot parse: {stripped}")
        kind, name, addr, raw = m.groups()
        data = bytes(int(x, 16) for x in re.findall(r"0x([0-9A-Fa-f]{2})", raw))
        sites.append((kind, name, int(addr, 16), data, number))
    return sites


def imports(pe):
    """{IAT slot VA: (dll lower case, function name or ordinal)} of a PeView."""
    d = pe.d
    e = struct.unpack_from("<I", d, 0x3C)[0]
    rva = struct.unpack_from("<I", d, e + 24 + 96 + 8)[0]
    out = {}
    o = pe.offset(pe.base + rva)
    while o is not None:
        oft, _, _, name, ft = struct.unpack_from("<IIIII", d, o)
        if not name:
            break
        dll = d[pe.offset(pe.base + name):].split(b"\0", 1)[0].decode("ascii", "replace").lower()
        i = 0
        while True:
            thunk = struct.unpack_from("<I", d, pe.offset(pe.base + (oft or ft)) + 4 * i)[0]
            if not thunk:
                break
            if thunk & 0x80000000:
                fn = "#%d" % (thunk & 0xFFFF)
            else:
                fn = d[pe.offset(pe.base + thunk) + 2:].split(b"\0", 1)[0].decode("ascii", "replace")
            out[pe.base + ft + 4 * i] = (dll, fn)
            i += 1
        o += 20
    return out


def decode_check(sites, problems, tag):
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
                problems.append(f"[{tag}] {name} @0x{addr:08X}: displaced bytes contain '{ins.mnemonic} {ins.op_str}'")
        if end != len(data):
            problems.append(f"[{tag}] {name} @0x{addr:08X}: {len(data)} displaced bytes do not end on an instruction "
                            f"boundary (decoded {end})")
    return count


def check_module(mod, require_decode, hashes):
    cfg = MODULES[mod]
    table = ROOT / "src" / mod / f"hook_table_{mod}.h"
    sources = ROOT / "src" / mod
    original = ROOT.joinpath("backup-original", *cfg["folder"], cfg["exe"] + ".exe")
    patched = ROOT / "patched" / (cfg["exe"] + ".exe")
    problems = []
    sites = parse(table)
    by_name, spans, addresses = {}, [], {}
    for site in sites:
        kind, name, addr, data, _ = site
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

    def resolve(what):
        return by_name[what][2] if isinstance(what, str) else what

    # 2. files and hashes
    record = hashes.get("files", {}).get(cfg["exe"])
    if not record:
        problems.append(f"patched\\hashes.json has no entry for {cfg['exe']}")
    files = []
    for path, key in ((original, "original_sha256"), (patched, "patched_sha256")):
        if not path.exists():
            problems.append(f"{path} is missing")
            continue
        digest = hashlib.sha256(path.read_bytes()).hexdigest()
        if record and digest != record[key]:
            problems.append(f"{path.name} ({key}): sha256 {digest} is not the recorded {record[key]}")
        files.append(path)
    import_tables = {}
    for path in files:
        pe = PeView(path)
        import_tables[path] = imports(pe)
        tag = path.parent.name + "\\" + path.name
        # 3, 4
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
    if patched in import_tables:
        wanted = (f"rc627{mod}.dll", "rc627_anchor")
        if wanted not in import_tables[patched].values():
            problems.append(f"patched\\{patched.name} does not import {wanted[0]}!{wanted[1]}")
        if original in import_tables:
            old = import_tables[original]
            new = {slot: v for slot, v in import_tables[patched].items() if v != wanted}
            if old != new:
                problems.append(f"patched\\{patched.name}: an existing import slot moved or changed")

    # 5. relations
    def need(*names):
        missing = [n for n in names if isinstance(n, str) and n not in by_name]
        if missing:
            problems.append(f"relation needs site(s) missing from the table: {', '.join(missing)}")
        return not missing

    for call, target in cfg["calls"]:
        if not need(call, target):
            continue
        _, _, addr, data, _ = by_name[call]
        rel = int.from_bytes(data[1:5], "little", signed=True)
        if data[0] != 0xE8 or addr + 5 + rel != resolve(target):
            problems.append(f"{call} is not `call 0x{resolve(target):08X}`")
    for slot, target in cfg["slots"]:
        if need(slot, target) and int.from_bytes(by_name[slot][3], "little") != resolve(target):
            problems.append(f"{slot} does not hold 0x{resolve(target):08X}")
    for start, inner, length in cfg["inside"]:
        if need(start, inner) and not by_name[start][2] < by_name[inner][2] < by_name[start][2] + length:
            problems.append(f"{inner} is not inside the function at {start}")
    if cfg["vtables"] and need("kReceiveLoop", "kRecvMismatchTail", "kRecvRearm", "kReleasePacket", "kDeleteArray"):
        # fixed offsets of the shared transport code; the tail calls the release function; delete[] is a thunk
        loop, tail, rearm = by_name["kReceiveLoop"][2], by_name["kRecvMismatchTail"], by_name["kRecvRearm"][2]
        data = tail[3]
        if tail[2] != loop + 0x642 or rearm != loop + 0x7C3:
            problems.append("the receive loop's tail / re-arm point are not at +0x642 / +0x7C3")
        if len(data) != 31 or data[:6] != bytes.fromhex("837dfc007414") or data[21] != 0xE8 or data[26] != 0xE9:
            problems.append("kRecvMismatchTail is not `cmp [ebp-4],0 / jz +14h / ... / call / jmp`")
        elif tail[2] + 26 + int.from_bytes(data[22:26], "little", signed=True) != by_name["kReleasePacket"][2]:
            problems.append("kRecvMismatchTail does not call kReleasePacket")
        if by_name["kDeleteArray"][3][:2] != b"\xFF\x25":
            problems.append("kDeleteArray is not `jmp dword ptr [imm32]`")
    for first, second in cfg["adjacent"]:
        if need(first, second) and by_name[first][2] + len(by_name[first][3]) != by_name[second][2]:
            problems.append(f"{second} does not start where {first} ends")
    text = table.read_text(encoding="utf-8")
    constants = {m.group(1): int(m.group(2), 16)
                 for m in re.finditer(r"const uintptr_t (k\w+) = (0x[0-9A-Fa-f]+);", text)}
    for constant, slot, index in cfg["vtables"]:
        if constant not in constants:
            problems.append(f"{constant} is not defined in {table.name}")
        elif need(slot) and constants[constant] + 4 * index != by_name[slot][2]:
            problems.append(f"{constant} + 4*{index} is not the address of {slot}")
    if "kClientConnCtorVtbl" in by_name and "kClientConnVtbl" in constants:
        data = by_name["kClientConnCtorVtbl"][3]
        if data[:2] != b"\xC7\x00" or int.from_bytes(data[2:6], "little") != constants["kClientConnVtbl"]:
            problems.append("kClientConnCtorVtbl is not `mov dword ptr [eax], kClientConnVtbl`")
    for name in cfg["system_time"]:
        if not need(name):
            continue
        data = by_name[name][3]
        slot = int.from_bytes(data[2:6], "little")
        if len(data) != 6 or data[:2] != b"\xFF\x15":
            problems.append(f"{name} is not `call dword ptr [imm32]`")
        for path, table_ in import_tables.items():
            if table_.get(slot) != ("kernel32.dll", "SetSystemTime"):
                problems.append(f"{name}: import slot 0x{slot:08X} of {path.parent.name}\\{path.name} is "
                                f"{table_.get(slot)}, not kernel32!SetSystemTime")
    if cfg["system_time"] and files:
        # nothing else in the file calls SetSystemTime: the table lists every call site
        pe = PeView(files[0])
        slots = {s for s, v in import_tables[files[0]].items() if v == ("kernel32.dll", "SetSystemTime")}
        listed = {by_name[n][2] for n in cfg["system_time"] if n in by_name}
        for slot in slots:
            pattern = b"\xFF\x15" + struct.pack("<I", slot)
            for _, va, _, ro, rs in pe.secs:
                blob = pe.d[ro:ro + rs]
                at = blob.find(pattern)
                while at >= 0:
                    if pe.base + va + at not in listed:
                        problems.append(f"SetSystemTime is also called at 0x{pe.base + va + at:08X} (not in the table)")
                    at = blob.find(pattern, at + 1)
    for name, jcc in cfg["traps"]:
        if need(name) and by_name[name][3] != bytes([jcc, 0x01, 0xCC]):
            problems.append(f"{name} is not `{jcc:02x} 01 cc`")
    if mod == "ma" and need("kCheatCodeRegistration", "kCheatCode"):
        data = by_name["kCheatCodeRegistration"][3]
        if data[0] != 0x68 or int.from_bytes(data[1:5], "little") != by_name["kCheatCode"][2]:
            problems.append("kCheatCodeRegistration does not push the handler address")
        if files:  # the handler has exactly this one reference
            pe = PeView(files[0])
            pattern = struct.pack("<I", by_name["kCheatCode"][2])
            hits = sum(pe.d[ro:ro + rs].count(pattern) for _, _, _, ro, rs in pe.secs)
            if hits != 1:
                problems.append(f"the PqCheatCode handler address occurs {hits} times in the file, expected 1")
    if mod == "ma":  # round 18: both handlers are registered once and referenced nowhere else; the gate and the
        # handler agree on the "logged in" byte; the login job handler has a single exit
        for reg, handler in (("kLoginJobOkRegistration", "kLoginJobOk"), ("kNotifyConnectRegistration", "kNotifyConnect")):
            if not need(reg, handler):
                continue
            data = by_name[reg][3]
            if data[0] != 0x68 or int.from_bytes(data[1:5], "little") != by_name[handler][2]:
                problems.append(f"{reg} does not push the address of {handler}")
            if files:
                pe = PeView(files[0])
                pattern = struct.pack("<I", by_name[handler][2])
                hits = sum(pe.d[ro:ro + rs].count(pattern) for _, _, _, ro, rs in pe.secs)
                if hits != 1:
                    problems.append(f"the address of {handler} occurs {hits} times in the file, expected 1")
        if need("kLoginJobOkRegistration") and by_name["kLoginJobOkRegistration"][3][5:10] != bytes.fromhex("6801002f1f"):
            problems.append("kLoginJobOkRegistration does not register job key 0x1F2F0001")
        if need("kLoginGate", "kLoginJobOkSetFlag") and (
                by_name["kLoginGate"][3][3:7] != by_name["kLoginJobOkSetFlag"][3][2:6]
                or by_name["kLoginJobOkSetFlag"][3][6] != 1):
            problems.append("the receive gate and the login job handler do not use the same session byte")
        if files and need("kLoginJobOk", "kLoginJobOkEnd"):
            pe = PeView(files[0])
            start, end = by_name["kLoginJobOk"][2], by_name["kLoginJobOkEnd"][2] + 6
            body = pe.d[pe.offset(start):pe.offset(end)]
            if body.count(b"\x5D\xC2\x0C\x00") != 1 or pe.d[pe.offset(end):pe.offset(end) + 1] != b"\xCC":
                problems.append("the login job handler does not have exactly one `pop ebp / ret 0Ch` before its padding")

    if mod == "ma":  # round 20: the content flag reader and everything that calls it
        calls = sorted(n for n in by_name if re.fullmatch(r"kContentFlagCall\d+", n))
        store, offset = constants.get("kContentStore"), constants.get("kContentMapOffset")
        if store is None or offset is None:
            problems.append(f"kContentStore / kContentMapOffset are not defined in {table.name}")
        elif need("kContentFlag", "kContentStoreMap", "kContentHandlerStore", "kContentHandler",
                  "kContentHandlerRegistration", "kContentFlagEnd", "kContentHandlerEnd", "kContentKey2010",
                  "kContentKey2011"):
            reader, accessor = by_name["kContentFlag"][2], by_name["kContentStoreMap"]
            if accessor[3][-5:] != b"\x05" + struct.pack("<I", offset):
                problems.append("kContentStoreMap does not end with `add eax, kContentMapOffset`")
            listed = set()
            for name in calls:
                _, _, addr, data, _ = by_name[name]
                # mov ecx, kContentStore / call kContentStoreMap / mov ecx, eax / call kContentFlag
                good = (len(data) == 17 and data[0] == 0xB9 and int.from_bytes(data[1:5], "little") == store
                        and data[5] == 0xE8 and addr + 10 + int.from_bytes(data[6:10], "little", signed=True) == accessor[2]
                        and data[10:12] == b"\x8B\xC8" and data[12] == 0xE8
                        and addr + 17 + int.from_bytes(data[13:17], "little", signed=True) == reader)
                if not good:
                    problems.append(f"{name} is not `mov ecx, store / call map accessor / mov ecx, eax / call reader`")
                listed.add(addr + 12)
            data = by_name["kContentHandlerStore"][3]
            if data[4] != 0xB9 or int.from_bytes(data[5:9], "little") != store or data[:3] != b"\x83\xC0\x14":
                problems.append("kContentHandlerStore is not `add eax,14h / push eax / mov ecx, kContentStore / call`")
            if by_name["kContentFlagEnd"][3] != bytes.fromhex("8be55dc20800"):
                problems.append("kContentFlagEnd is not `mov esp,ebp / pop ebp / ret 8`")
            if by_name["kContentHandlerEnd"][3] != bytes.fromhex("8be55dc20400"):
                problems.append("kContentHandlerEnd is not `mov esp,ebp / pop ebp / ret 4`")
            data = by_name["kContentHandlerRegistration"][3]
            if data[0] != 0x68 or int.from_bytes(data[1:5], "little") != by_name["kContentHandler"][2]:
                problems.append("kContentHandlerRegistration does not push the handler address")
            # the two keys of the EXE are the two keys the DLL forces (src\ma\guild_keys.h)
            header = (sources / "guild_keys.h").read_text(encoding="utf-8")
            keys = re.findall(r'const wchar_t\* const (kKeyGuild\d+) = L"(\w+)";', header)
            for site, (constant, text_) in zip(("kContentKey2010", "kContentKey2011"), keys):
                if by_name[site][3] != (text_ + "\0").encode("utf-16-le"):
                    problems.append(f"{site} is not the UTF-16 text of {constant} ({text_})")
            if len(keys) != 2:
                problems.append("guild_keys.h does not define exactly two keys")
            if files:
                pe = PeView(files[0])
                # every `call reader` of the file is listed (nothing else reads the content map through it), the
                # reader's address is stored nowhere (no indirect call), the handler has its one reference, and
                # each call site pushes one of the two key strings shortly before
                found, key_at = set(), {by_name["kContentKey2010"][2], by_name["kContentKey2011"][2]}
                for _, va, _, ro, rs in pe.secs:
                    blob = pe.d[ro:ro + rs]
                    if struct.pack("<I", reader) in blob:
                        problems.append("the address of kContentFlag is stored in the file (indirect use)")
                    at = blob.find(b"\xE8")
                    while at >= 0:
                        if at + 5 <= len(blob) and pe.base + va + at + 5 + int.from_bytes(
                                blob[at + 1:at + 5], "little", signed=True) == reader:
                            found.add(pe.base + va + at)
                        at = blob.find(b"\xE8", at + 1)
                if found != listed:
                    problems.append("calls of kContentFlag in the file "
                                    + ", ".join(f"0x{a:X}" for a in sorted(found)) + " != listed "
                                    + ", ".join(f"0x{a:X}" for a in sorted(listed)))
                for call in sorted(listed):
                    before = pe.read(call - 48, 48)
                    pushes = [int.from_bytes(before[i + 1:i + 5], "little") for i in range(44) if before[i] == 0x68]
                    if not key_at & set(pushes):
                        problems.append(f"the call at 0x{call:X} does not push one of the two key strings before it")
                pattern = struct.pack("<I", by_name["kContentHandler"][2])
                hits = sum(pe.d[ro:ro + rs].count(pattern) for _, _, _, ro, rs in pe.secs)
                if hits != 1:
                    problems.append(f"the address of kContentHandler occurs {hits} times in the file, expected 1")
        if len(calls) != 9:
            problems.append(f"{len(calls)} kContentFlagCall sites listed, expected 9")

    if mod == "ma":  # round 21: the PrImproveSkill writer, its one reference, and every result its sender writes
        names = ("kImproveWrite", "kImproveWriteBody", "kPacketBaseWrite", "kImproveWriteSlot", "kImproveReplyAlloc",
                 "kImproveReplyVtbl", "kImproveCodeDefault", "kImproveCodeNoSkill", "kImproveCodeNoPower",
                 "kImproveCodeNoGp", "kImproveCodeFromGuild", "kImproveValueStore", "kImproveHandlerEnd",
                 "kGuildImproveNotFound", "kGuildImproveDone", "kGuildImproveEnd")
        vtable = constants.get("kPrImproveSkillVtbl")
        if vtable is None:
            problems.append(f"kPrImproveSkillVtbl is not defined in {table.name}")
        elif need(*names):
            writer, body = by_name["kImproveWrite"][2], by_name["kImproveWriteBody"]
            data = body[3]
            if data[-6:] != bytes.fromhex("8be55dc20400"):
                problems.append("kImproveWriteBody does not end with `mov esp,ebp / pop ebp / ret 4`")
            base_call = body[2] + 10
            if data[10] != 0xE8 or base_call + 5 + int.from_bytes(data[11:15], "little", signed=True) != \
                    by_name["kPacketBaseWrite"][2]:
                problems.append("kImproveWriteBody does not call kPacketBaseWrite first")
            if by_name["kPacketBaseWrite"][3] != bytes.fromhex("558bec51894dfc8be55dc20400"):
                problems.append("kPacketBaseWrite is not an empty thiscall function with one argument")
            # the two reads of the object: mov dx,[ecx+14h] / mov dl,[ecx+16h]; the two writer slots +20h / +1Ch
            if data[18:22] != bytes.fromhex("668b5114") or data[53:56] != bytes.fromhex("8a5116") or \
                    data[45:50] != bytes.fromhex("8b4220ffd0") or data[77:82] != bytes.fromhex("8b421cffd0"):
                problems.append("kImproveWriteBody is not `u16 [ecx+14h] -> slot +20h, u8 [ecx+16h] -> slot +1Ch`")
            reply = by_name["kImproveReplyVtbl"][3]
            if reply[:2] != b"\xC7\x02" or int.from_bytes(reply[2:6], "little") != vtable:
                problems.append("kImproveReplyVtbl is not `mov dword ptr [edx], kPrImproveSkillVtbl`")
            # the results the handler and the guild function write are the 580 values of src\gs\wire_skillresult.h
            header = (ROOT / "src" / "gs" / "wire_skillresult.h").read_text(encoding="utf-8")
            values = {m.group(1): int(m.group(2)) for m in re.finditer(r"\b(kImprove580\w+) = (\d+)", header)}
            size = re.search(r"kImproveReplySize = (0x[0-9A-Fa-f]+);", header)
            wanted = (("kImproveCodeDefault", 9, "kImprove580Failed"), ("kImproveCodeNoSkill", 9, "kImprove580Invalid"),
                      ("kImproveCodeNoPower", 9, "kImprove580NoPower"), ("kImproveCodeNoGp", 9, "kImprove580NoGuildPoint"),
                      ("kGuildImproveNotFound", 3, "kImprove580Failed"), ("kGuildImproveDone", 3, "kImprove580Done"))
            for site, index, constant in wanted:
                if constant not in values:
                    problems.append(f"wire_skillresult.h does not define {constant}")
                elif by_name[site][3][index] != values[constant]:
                    problems.append(f"{site} writes {by_name[site][3][index]}, wire_skillresult.h says {constant} = "
                                    f"{values[constant]}")
            if sorted(values.values()) != [4, 6, 7, 8, 9]:
                problems.append(f"wire_skillresult.h: the 580 results are {sorted(values.values())}, expected 4 6 7 8 9")
            if not size or int(size.group(1), 16) != by_name["kImproveReplyAlloc"][3][1]:
                problems.append("kImproveReplyAlloc does not allocate kImproveReplySize bytes")
            if by_name["kImproveHandlerEnd"][3] != bytes.fromhex("8be55dc20400"):
                problems.append("kImproveHandlerEnd is not `mov esp,ebp / pop ebp / ret 4`")
            if by_name["kGuildImproveEnd"][3] != bytes.fromhex("8be55dc20800"):
                problems.append("kGuildImproveEnd is not `mov esp,ebp / pop ebp / ret 8`")
            if files:
                pe = PeView(files[0])
                handler, handler_end = 0x481D20, by_name["kImproveHandlerEnd"][2] + 6
                guild, guild_end = 0x495A80, by_name["kGuildImproveEnd"][2] + 6
                # the writer is referenced by its vtable slot only (no direct call or jump, no second pointer); the
                # vtable is stored by the class factory and by the handler; the handler is registered once
                counts = {writer: 0, vtable: 0, handler: 0}
                direct = []
                for _, va, _, ro, rs in pe.secs:
                    blob = pe.d[ro:ro + rs]
                    for value in counts:
                        counts[value] += blob.count(struct.pack("<I", value))
                    for opcode in (b"\xE8", b"\xE9"):
                        at = blob.find(opcode)
                        while at >= 0:
                            if at + 5 <= len(blob) and pe.base + va + at + 5 + int.from_bytes(
                                    blob[at + 1:at + 5], "little", signed=True) == writer:
                                direct.append(pe.base + va + at)
                            at = blob.find(opcode, at + 1)
                if counts[writer] != 1 or direct:
                    problems.append(f"the PrImproveSkill writer is referenced {counts[writer]} times and called "
                                    f"directly from {[hex(a) for a in direct]}, expected 1 and none")
                if counts[vtable] != 2:
                    problems.append(f"the PrImproveSkill vtable is stored {counts[vtable]} times, expected 2")
                if counts[handler] != 1:
                    problems.append(f"the PqImproveSkill handler address occurs {counts[handler]} times, expected 1")
                # every store into the reply's result byte inside the handler is a listed site
                code = pe.read(handler, handler_end - handler)
                found = set()
                for i in range(len(code) - 3):
                    if code[i] == 0xC6 and 0x40 <= code[i + 1] <= 0x47 and code[i + 1] != 0x45 and code[i + 2] == 0x16:
                        found.add(handler + i)
                    if code[i] == 0x88 and code[i + 1] in (0x41, 0x42, 0x48, 0x50, 0x51) and code[i + 2] == 0x16:
                        found.add(handler + i)
                listed = {by_name[n][2] + 6 for n in ("kImproveCodeDefault", "kImproveCodeNoSkill",
                                                      "kImproveCodeNoPower", "kImproveCodeNoGp")}
                listed.add(by_name["kImproveCodeFromGuild"][2] + 11)
                if found != listed:
                    problems.append("stores into PrImproveSkill +16h in the handler "
                                    + ", ".join(f"0x{a:X}" for a in sorted(found)) + " != listed "
                                    + ", ".join(f"0x{a:X}" for a in sorted(listed)))
                # 0x495A80 returns one of exactly two immediates: mov byte [ebp-N], imm / ... / mov al,[ebp-N]
                code = pe.read(guild, guild_end - guild)
                answers = set()
                for i in range(len(code) - 3):
                    if code[i:i + 2] == b"\x8A\x45":  # mov al, [ebp+disp8]
                        slot = code[i + 2]
                        for j in range(len(code) - 4):
                            if code[j:j + 3] == bytes([0xC6, 0x45, slot]):
                                answers.add((guild + j, code[j + 3]))
                expected = {(by_name["kGuildImproveNotFound"][2], by_name["kGuildImproveNotFound"][3][3]),
                            (by_name["kGuildImproveDone"][2], by_name["kGuildImproveDone"][3][3])}
                if answers != expected:
                    problems.append(f"0x495A80 answers {sorted(answers)}, listed {sorted(expected)}")

    # 6. usage
    source = "\n".join(p.read_text(encoding="utf-8") for p in sources.glob("*.cpp"))
    for _, name, _, _, line in sites:
        if not re.search(rf"\b{name}\b", source):
            problems.append(f"{name} (table line {line}) is not used by any src\\{mod}\\*.cpp")

    hooks = sum(1 for s in sites if s[0] == "HOOK")
    print(f"check_hooks_agents[{mod}]: {len(sites)} sites ({hooks} detours, {len(sites) - hooks} expectations) vs "
          + ", ".join(p.parent.name + "\\" + p.name for p in files))
    decoded = decode_check(sites, problems, mod)
    if decoded is None:
        print(f"check_hooks_agents[{mod}]: instruction decode skipped (no capstone module in this interpreter)")
        if require_decode:
            problems.append("--require-decode: capstone is not available, the prologues were not decoded")
    else:
        print(f"check_hooks_agents[{mod}]: {decoded} detour prologues decode to whole, position independent instructions")
    for p in problems:
        print(f"  FAIL [{mod}]", p)
    return not problems


def main():
    args = sys.argv[1:]
    require_decode = "--require-decode" in args
    mods = [a for a in args if not a.startswith("--")] or list(MODULES)
    hashes = json.loads((ROOT / "patched" / "hashes.json").read_text(encoding="utf-8"))
    ok = True
    for mod in mods:
        if mod not in MODULES:
            raise SystemExit(f"unknown module {mod}")
        ok = check_module(mod, require_decode, hashes) and ok
    if ok:
        print("check_hooks_agents: all expected bytes match, call sites, vtable slots, imports and hashes are consistent")
    return 0 if ok else 1


if __name__ == "__main__":
    sys.exit(main())

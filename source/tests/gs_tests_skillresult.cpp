// Area "skillresult" (round 21): the rule of wire_skillresult.h and the bytes of the original EXE the detour relies on.
#include "../src/gs/hook_table_skillresult.h"
#include "../src/gs/wire_skillresult.h"
#include "gs_tests_stage3.h"

using namespace rc627::gs;

RC627_TEST(skillresult_rule) {
    // 0..5 mean the same in the 590 and the 627 client; 6..9 moved up by one; nothing else is ever sent by 580
    for (unsigned value = 0; value < 256; value++) {
        const uint8_t sent = improve_result_627((uint8_t)value);
        if (value >= 6 && value <= 9) CHECK(sent == value + 1);
        else CHECK(sent == value);
    }
    CHECK(improve_result_627(kImprove580Invalid) == kImprove627Invalid && kImprove627Invalid == 4);
    CHECK(improve_result_627(kImprove580Done) == kImprove627Done && kImprove627Done == 7);  // the client's `cmp eax,7`
    CHECK(improve_result_627(kImprove580Failed) == kImprove627Failed && kImprove627Failed == 8);
    CHECK(improve_result_627(kImprove580NoPower) == kImprove627NoPower && kImprove627NoPower == 9);
    CHECK(improve_result_627(kImprove580NoGuildPoint) == kImprove627NoGuildPoint && kImprove627NoGuildPoint == 10);
    // no 580 answer becomes the new 627 value "already learned"
    for (unsigned value = 0; value < 256; value++) CHECK(improve_result_627((uint8_t)value) != kImprove627Learned);
    // the conversion is not applied twice by accident: the hook converts a copy, the object keeps the 580 value
    uint8_t object[kImproveReplySize], copy[kImproveReplySize];
    for (size_t i = 0; i < sizeof(object); i++) object[i] = (uint8_t)(0xA0 + i);
    // the 25th live run: PrImproveSkill words[0] = 0x00060002 = level 2, result 6
    object[kImproveReplyValue] = 2; object[kImproveReplyValue + 1] = 0; object[kImproveReplyResult] = 6;
    CHECK(improve_reply_627(object, copy));
    CHECK(copy[kImproveReplyResult] == 7 && object[kImproveReplyResult] == 6);
    for (size_t i = 0; i < sizeof(object); i++)
        if (i != kImproveReplyResult) CHECK(copy[i] == object[i]);
    object[kImproveReplyResult] = 4;
    CHECK(!improve_reply_627(object, copy) && memcmp(object, copy, sizeof(object)) == 0);
    object[kImproveReplyResult] = 9;
    CHECK(improve_reply_627(object, copy) && copy[kImproveReplyResult] == 10);
    CHECK(kImproveReplyValue + 2 == kImproveReplyResult && kImproveReplyResult < kImproveReplySize);
}

RC627_TEST(skillresult_exe_bytes) {
    if (!rc627_test_exe()) { printf("gs_tests: no GameServer.exe given, skillresult EXE byte test skipped\n"); return; }
    using namespace stage3;
    const Site* sites[] = {&kImproveWrite,      &kImproveWriteBody,   &kPacketBaseWrite, &kImproveWriteSlot,
                           &kImproveReplyAlloc, &kImproveReplyVtbl,   &kImproveCodeDefault, &kImproveCodeInvalid,
                           &kImproveCodeDone,   &kImproveValueStore,  &kImproveHandlerEnd};
    for (const Site* s : sites) CHECK(exe_is((uint32_t)s->addr, s->bytes, s->len));

    std::vector<uint8_t> text;
    const uint32_t first = 0x401000, last = 0x8D1000;
    CHECK(rc627_test_exe_bytes(first, last - first, text) && text.size() == last - first);
    if (text.size() != last - first) return;
    auto at = [&](uint32_t va) { return &text[va - first]; };
    auto rel32_target = [&](uint32_t va) { int32_t r; memcpy(&r, at(va + 1), 4); return va + 5 + (uint32_t)r; };

    // ---- the writer: 5Eh bytes, thiscall with one argument (retn 4), the whole body is in the table ------------------------
    CHECK(kImproveWrite.addr == 0x435400 && kImproveWrite.len == 6);
    CHECK(kImproveWrite.addr + kImproveWrite.len == kImproveWriteBody.addr);
    CHECK(kImproveWriteBody.addr + kImproveWriteBody.len == 0x43545E && exe_ret(0x43545B, 4));
    static const uint8_t padding[] = {0xCC, 0xCC};
    CHECK(exe_is(0x43545E, padding));
    CHECK(rel32_target(0x435410) == kPacketBaseWrite.addr && exe_ret(0x733EDA, 4));
    // it reads the object twice and nowhere else: `mov dx,[ecx+14h]` and `mov dl,[ecx+16h]`
    const uint8_t* body = kImproveWriteBody.bytes;
    CHECK(body[18] == 0x66 && body[19] == 0x8B && body[20] == 0x51 && body[21] == kImproveReplyValue);
    CHECK(body[53] == 0x8A && body[54] == 0x51 && body[55] == kImproveReplyResult);
    CHECK(body[47] == 0x20 && body[79] == 0x1C);  // writer vtable +20h (u16), then +1Ch (u8)
    int object_reads = 0;
    for (size_t i = 0; i + 3 <= kImproveWriteBody.len; i++)
        if ((body[i] == 0x8B || body[i] == 0x8A) && body[i + 1] == 0x51) object_reads++;  // mov r,[ecx+disp8]
    // (8B 51 10 = mov edx,[ecx+10h] reads the ARCHIVE, twice; 66 8B 51 14 and 8A 51 16 read the object)
    CHECK(object_reads == 4);

    // ---- its references: slot 2 of the PrImproveSkill vtable, nothing calls or jumps to it directly ------------------------
    CHECK(exe_slot((uint32_t)kImproveWriteSlot.addr, (uint32_t)kImproveWrite.addr));
    CHECK(kImproveWriteSlot.addr == kPrImproveSkillVtbl + 8 && exe_rtti_name((uint32_t)kPrImproveSkillVtbl) == "PrImproveSkill");
    CHECK(exe_dword_count((uint32_t)kImproveWrite.addr) == 1);
    int direct = 0;
    for (uint32_t va = first; va + 5 <= last; va++)
        if ((*at(va) == 0xE8 || *at(va) == 0xE9) && rel32_target(va) == kImproveWrite.addr) direct++;
    CHECK(direct == 0);
    // the vtable is stored by the class factory 0x435350 and by the handler, nowhere else
    CHECK(exe_dword_count((uint32_t)kPrImproveSkillVtbl) == 2);
    static const uint8_t factory_vtbl[] = {0xC7, 0x00, 0xAC, 0x92, 0x8D, 0x00};
    CHECK(exe_is(0x435391, factory_vtbl));
    uint32_t stored;
    memcpy(&stored, kImproveReplyVtbl.bytes + 2, 4);
    CHECK(stored == kPrImproveSkillVtbl);

    // ---- the handler 0x6533D0: registered once, 18h byte reply, every result it writes is 7, 4 or 6 ------------------------
    CHECK(exe_dword_count(0x6533D0) == 1 && exe_ret(0x65379D, 4) && kImproveHandlerEnd.addr + 3 == 0x65379D);
    CHECK(kImproveReplyAlloc.bytes[1] == kImproveReplySize);
    // byte stores into a field of a packet object: C6 40..47 disp8 imm8 (the frame's own bytes are C6 45 / C6 85)
    auto stores = [&](uint32_t from, uint32_t to, uint8_t field, unsigned* mask) {
        int n = 0;
        *mask = 0;
        for (uint32_t va = from; va + 4 <= to; va++) {
            const uint8_t* p = at(va);
            if (p[0] == 0xC6 && p[1] >= 0x40 && p[1] <= 0x43 && p[2] == field && p[3] < 32) { n++; *mask |= 1u << p[3]; }
        }
        return n;
    };
    unsigned mask = 0;
    CHECK(stores(0x6533D0, 0x6537A0, kImproveReplyResult, &mask) == 3);
    CHECK(mask == ((1u << kImprove580Failed) | (1u << kImprove580Invalid) | (1u << kImprove580Done)));
    CHECK(kImproveCodeDefault.bytes[6] == kImprove580Failed && kImproveCodeInvalid.bytes[6] == kImprove580Invalid &&
          kImproveCodeDone.bytes[6] == kImprove580Done);
    CHECK(kImproveCodeDefault.addr + 3 == 0x653486 && kImproveCodeInvalid.addr + 3 == 0x6534A8 &&
          kImproveCodeDone.addr + 3 == 0x6536B2);
    CHECK(kImproveValueStore.bytes[13] == kImproveReplyValue);

    // ---- the other skill replies of the GameServer send only values that mean the same in the 627 client (0..5) -----------
    // PrAcquireUserSkill +14h (handler 0x6529F0): 0, 1, 2, 3, 4
    CHECK(stores(0x6529F0, 0x652C71, 0x14, &mask) == 8 && mask == 0x1F);
    // PrAcquireCarSkill +18h (handler 0x652C80): 0, 4, 5
    CHECK(stores(0x652C80, 0x6533AC, 0x18, &mask) == 7 && mask == ((1u << 0) | (1u << 4) | (1u << 5)));
    CHECK(exe_dword_count(0x6529F0) == 1 && exe_dword_count(0x652C80) == 1);
}

// rc627gs area "skillresult" (round 21, specs-20261125\round25-defects.md section 3; result
// specs-20261125\native-round21-skill-result-remap.md). No JS prototype; nothing of this has been run against a live
// client.
//
// The 627 client put a new value (6 = stLearnedSkill) into the result numbers that the skill replies share, so the
// improve results of 580 are one too low for it: a successful improvement (580: 6) is shown as "already learned"
// under the title "skill learning failed", and the client does not take the new improve points (it does that for 7).
// Tables and addresses: wire_skillresult.h.
//
//   skill_result_remap   PrImproveSkill writer 0x435400 detoured (thiscall, one argument; its only reference is slot 2
//                        of the PrImproveSkill vtable 0x8D92AC). The original writer runs on a copy of the 18h byte
//                        object whose result (+16h) is in 627 numbers: 6 -> 7, 7 -> 8, 8 -> 9, 9 -> 10, anything else
//                        as it is. The packet object itself is not changed. The only sender is the PqImproveSkill
//                        handler 0x6533D0 (car skills; it writes 4, 6 or 7).
//                        PrAcquireUserSkill (0..4) and PrAcquireCarSkill (0, 4, 5) use numbers that did not move and
//                        are not touched.
// The MessengerAgent sends the same class for guild skills: rc627ma h_skill_result.cpp.
#include "../common/log.h"
#include "gs.h"
#include "hook_table_skillresult.h"
#include "wire_skillresult.h"

namespace rc627 {
namespace gs {
namespace {

typedef int(__fastcall* WriteFn)(void* packet, void* edx, void* archive);  // thiscall(packet, archive) retn 4
WriteFn g_write_original = nullptr;
volatile LONG g_converted = 0, g_unchanged = 0, g_foreign = 0;

int __fastcall hook_improve_write(void* packet, void*, void* archive) {
    if (*(const uintptr_t*)packet != kPrImproveSkillVtbl) {  // a class that inherited the writer: none in 580
        const LONG n = InterlockedIncrement(&g_foreign);
        if (n <= 5)
            log_printf("skillresult: writer 0x435400 called for an object with vtable 0x%08X #%ld, not converted",
                       (unsigned)*(const uintptr_t*)packet, n);
        return g_write_original(packet, nullptr, archive);
    }
    uint8_t copy[kImproveReplySize];
    if (!improve_reply_627((const uint8_t*)packet, copy)) {
        const LONG n = InterlockedIncrement(&g_unchanged);
        if (n <= 5)
            log_printf("skillresult: PrImproveSkill result %u sent as it is #%ld (first 5 logged)",
                       (unsigned)copy[kImproveReplyResult], n);
        return g_write_original(packet, nullptr, archive);
    }
    const LONG n = InterlockedIncrement(&g_converted);
    if (n <= 20 || n % 1000 == 0)
        log_printf("skillresult: PrImproveSkill result %u -> %u for the 627 client, value %u (converted #%ld)",
                   (unsigned)((const uint8_t*)packet)[kImproveReplyResult], (unsigned)copy[kImproveReplyResult],
                   (unsigned)*(const uint16_t*)(copy + kImproveReplyValue), n);
    return g_write_original(copy, nullptr, archive);
}

bool install_remap() {
    if (kImproveWrite.addr + kImproveWrite.len != kImproveWriteBody.addr ||
        *(const uint32_t*)kImproveWriteSlot.bytes != kImproveWrite.addr ||
        *(const uint32_t*)(kImproveReplyVtbl.bytes + 2) != kPrImproveSkillVtbl ||
        kImproveWriteSlot.addr != kPrImproveSkillVtbl + 8) {
        log_printf("skillresult: the table does not agree with itself");
        return false;
    }
    if (!expect(kImproveWriteBody) || !expect(kPacketBaseWrite) || !expect(kImproveWriteSlot) ||
        !expect(kImproveReplyAlloc) || !expect(kImproveReplyVtbl) || !expect(kImproveCodeDefault) ||
        !expect(kImproveCodeInvalid) || !expect(kImproveCodeDone) || !expect(kImproveValueStore) ||
        !expect(kImproveHandlerEnd))
        return false;
    // the object size, the two fields the writer reads and the three values the handler writes are those of
    // wire_skillresult.h
    if (kImproveReplyAlloc.bytes[1] != kImproveReplySize || kImproveWriteBody.bytes[21] != kImproveReplyValue ||
        kImproveWriteBody.bytes[55] != kImproveReplyResult || kImproveCodeDefault.bytes[5] != kImproveReplyResult ||
        kImproveCodeDefault.bytes[6] != kImprove580Failed || kImproveCodeInvalid.bytes[6] != kImprove580Invalid ||
        kImproveCodeDone.bytes[6] != kImprove580Done || kImproveValueStore.bytes[13] != kImproveReplyValue) {
        log_printf("skillresult: the table and wire_skillresult.h disagree");
        return false;
    }
    if (!detour(kImproveWrite, hook_improve_write, &g_write_original)) return false;
    log_printf("skillresult: skill_result_remap=1: PrImproveSkill writer 0x435400 detoured, the result is sent in 627 "
               "numbers (580 %u done -> %u, %u failed -> %u, %u -> %u, %u -> %u; %u and everything below 6 unchanged). "
               "PrAcquireUserSkill / PrAcquireCarSkill are not touched",
               (unsigned)kImprove580Done, (unsigned)kImprove627Done, (unsigned)kImprove580Failed,
               (unsigned)kImprove627Failed, (unsigned)kImprove580NoPower, (unsigned)kImprove627NoPower,
               (unsigned)kImprove580NoGuildPoint, (unsigned)kImprove627NoGuildPoint, (unsigned)kImprove580Invalid);
    return true;
}

}  // namespace

// Switch of this area (development only): skill_result_remap.
bool install_skillresult() {
    bool ok = true;
    if (dev_switch(L"skill_result_remap")) ok = install_remap() && ok;
    return ok;
}

}  // namespace gs
}  // namespace rc627

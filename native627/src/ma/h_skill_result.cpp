// rc627ma: the result byte of PrImproveSkill (guild skill improvement) in the numbers of the 627 client (round 21,
// spec ..\..\..\specs-20261125\round25-defects.md section 3, result
// ..\..\..\specs-20261125\native-round21-skill-result-remap.md).
//
// Why: the skill replies share one result -> message function in the client, and 627 put a new value into the middle
// of its numbers (6 = stLearnedSkill). The improve results of the 580 servers are therefore one too low for the 627
// client: the MessengerAgent answers a successful guild skill improvement with 6, the client shows "skill learning
// failed / already learned" (25th live run: PrImproveSkill{level 2, result 6}) and does not refresh the skill
// window, which it does for 7. Tables with the addresses of both clients: ..\gs\wire_skillresult.h.
//
// What: the writer of the class, 0x422320 (its only reference is slot 2 of the PrImproveSkill vtable), is detoured.
// The original writer runs on a copy of the 18h byte object whose result (+16h) is converted: 6 -> 7 (done),
// 7 -> 8 (failed), 8 -> 9 (no power), 9 -> 10 (guild points short); 4 (no such skill) and anything else as it is.
// The packet object itself is not changed. The only sender is the PqImproveSkill handler 0x481D20.
// PrAcquireGuildSkill (0x482580: 0..4) is not touched: both clients read its 1..4 with a switch of their own that
// did not change, and 0 means the same in both.
// The GameServer sends the same class for car skills: rc627gs area "skillresult".
// Switch: [features] skill_result_remap (default on). Not run against a live client yet.
#include "../common/log.h"
#include "../gs/wire_skillresult.h"
#include "ma.h"

namespace rc627 {
namespace ma {
namespace {

using gs::kImproveReplyResult;
using gs::kImproveReplySize;
using gs::kImproveReplyValue;

typedef int(__fastcall* WriteFn)(void* packet, void* edx, void* archive);  // thiscall(packet, archive) ret 4
WriteFn g_original_write = nullptr;
volatile LONG g_converted = 0, g_unchanged = 0, g_foreign = 0;

int __fastcall hook_improve_write(void* packet, void*, void* archive) {
    LONG n;
    if (*(const uintptr_t*)packet != kPrImproveSkillVtbl) {  // a class that inherited the writer: none in 580
        if (agent::should_log(&g_foreign, &n))
            log_printf("skill_result: writer 0x%X called for an object with vtable 0x%08X #%ld, not converted",
                       (unsigned)kImproveWrite.addr, (unsigned)*(const uintptr_t*)packet, n);
        return g_original_write(packet, nullptr, archive);
    }
    uint8_t copy[kImproveReplySize];
    if (!gs::improve_reply_627((const uint8_t*)packet, copy)) {
        if (agent::should_log(&g_unchanged, &n))
            log_printf("skill_result: PrImproveSkill result %u sent as it is #%ld", (unsigned)copy[kImproveReplyResult], n);
        return g_original_write(packet, nullptr, archive);
    }
    if (agent::should_log(&g_converted, &n))
        log_printf("skill_result: PrImproveSkill result %u -> %u for the 627 client, level %u (converted #%ld)",
                   (unsigned)((const uint8_t*)packet)[kImproveReplyResult], (unsigned)copy[kImproveReplyResult],
                   (unsigned)*(const uint16_t*)(copy + kImproveReplyValue), n);
    return g_original_write(copy, nullptr, archive);
}

}  // namespace

bool install_skill_result() {
    // the writer: whole body, the empty base writer, the vtable slot that is its only reference
    bool ok = agent::expect(kImproveWriteBody);
    ok = agent::expect(kPacketBaseWrite) && ok;
    ok = agent::expect(kImproveWriteSlot) && ok;
    // the sender: object size and class, every result it writes, the level
    ok = agent::expect(kImproveReplyAlloc) && ok;
    ok = agent::expect(kImproveReplyVtbl) && ok;
    ok = agent::expect(kImproveCodeDefault) && ok;
    ok = agent::expect(kImproveCodeNoSkill) && ok;
    ok = agent::expect(kImproveCodeNoPower) && ok;
    ok = agent::expect(kImproveCodeNoGp) && ok;
    ok = agent::expect(kImproveCodeFromGuild) && ok;
    ok = agent::expect(kImproveValueStore) && ok;
    ok = agent::expect(kImproveHandlerEnd) && ok;
    ok = agent::expect(kGuildImproveNotFound) && ok;
    ok = agent::expect(kGuildImproveDone) && ok;
    ok = agent::expect(kGuildImproveEnd) && ok;
    if (!ok) return false;
    // the table agrees with itself and with ../gs/wire_skillresult.h
    if (kImproveWrite.addr + kImproveWrite.len != kImproveWriteBody.addr ||
        *(const uint32_t*)kImproveWriteSlot.bytes != kImproveWrite.addr ||
        kImproveWriteSlot.addr != kPrImproveSkillVtbl + 8 ||
        *(const uint32_t*)(kImproveReplyVtbl.bytes + 2) != kPrImproveSkillVtbl ||
        kImproveReplyAlloc.bytes[1] != kImproveReplySize || kImproveWriteBody.bytes[21] != kImproveReplyValue ||
        kImproveWriteBody.bytes[55] != kImproveReplyResult || kImproveCodeDefault.bytes[9] != gs::kImprove580Failed ||
        kImproveCodeNoSkill.bytes[9] != gs::kImprove580Invalid || kImproveCodeNoPower.bytes[9] != gs::kImprove580NoPower ||
        kImproveCodeNoGp.bytes[9] != gs::kImprove580NoGuildPoint ||
        kGuildImproveNotFound.bytes[3] != gs::kImprove580Failed || kGuildImproveDone.bytes[3] != gs::kImprove580Done ||
        kImproveCodeFromGuild.bytes[13] != kImproveReplyResult || kImproveValueStore.bytes[10] != kImproveReplyValue) {
        log_printf("skill_result: the table and wire_skillresult.h disagree");
        return false;
    }
    if (!agent::detour(kImproveWrite, (WriteFn)hook_improve_write, &g_original_write)) return false;
    log_printf("skill_result: PrImproveSkill writer 0x%X detoured, the result is sent in 627 numbers (580 %u done -> %u, "
               "%u failed -> %u, %u no power -> %u, %u guild points -> %u; %u unchanged). PrAcquireGuildSkill is not touched",
               (unsigned)kImproveWrite.addr, (unsigned)gs::kImprove580Done, (unsigned)gs::kImprove627Done,
               (unsigned)gs::kImprove580Failed, (unsigned)gs::kImprove627Failed, (unsigned)gs::kImprove580NoPower,
               (unsigned)gs::kImprove627NoPower, (unsigned)gs::kImprove580NoGuildPoint,
               (unsigned)gs::kImprove627NoGuildPoint, (unsigned)gs::kImprove580Invalid);
    return true;
}

}  // namespace ma
}  // namespace rc627

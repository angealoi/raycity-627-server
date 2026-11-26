// rc627ra: 580 -> 627 KR wire conversion of what RaceAgent writes to game clients.
//
//   C19  result record 0x4CBBC0          + u16 (record+40) after every record
//        (PcRaceVictoryInfo, PcRaceResult, PcRaceResult_Match; 627 reader 0x46EDED)
//   C20  match member 0x510CB0           u32 0 x4 before the conditional tail (call 0x510D4D -> 0x510B50)
//        (PcMatchInfo, PcMatchGroupResult, PcMatchGroupResult_Tournament, PcRaceResult_Match; 627 reader 0x493A7C)
//   C21  PqNotifyMatchFee 0x428C50       + u8 0 at the end (627 reader 0x4D6F7E)
//   C16  PcAddNpc entry 0x531970         u8,u8,u16,u16 before the job list (call 0x531A87 -> 0x531F20)
//   D05  the::DestinationItem 0x6751C0   + u16 0 at the end (627 reader 0xE5126D)
//
// Every conversion happens only while the current thread serializes for a ClientTcpCommunicator (ctx.cpp); the
// Center link and writes outside a connection frame keep the 580 bytes. RaceAgent has no client version field, so
// every game client is taken to be 627 (580 clients are not supported any more).
//
// Each hook lets the 580 writer run unchanged and adds the missing values through the same archive, at the position
// the 627 reader expects. Rule prototype: race627-agent.js (C19..C21); differences are listed in NOTES.md.
#include "../common/log.h"
#include "ra.h"

namespace rc627 {
namespace ra {
namespace {

typedef void*(__cdecl* ArchiveFn)(void* archive, void* object);         // cdecl(archive, x) returns the archive
typedef int(__fastcall* WriteFn)(void* self, void* edx, void* archive);  // thiscall(this, archive) ret 4

// First few conversions of each kind are logged in full, then every 1000th, so a long race does not flood the log.
bool should_log(volatile LONG* counter, LONG* n) {
    *n = InterlockedIncrement(counter);
    return *n <= 5 || *n % 1000 == 0;
}

// ---- C19 ----------------------------------------------------------------------------------------------------------
ArchiveFn g_record = nullptr;
volatile LONG g_record_count = 0;

void* __cdecl hook_result_record(void* archive, void* record) {
    bool converted;
    void* result = result_record_write(archive, record, writing_to_client(), &converted,
                                       [&]() { return g_record(archive, record); });
    LONG n;
    if (converted && should_log(&g_record_count, &n))
        log_printf("race_result: record #%ld character=%u rank=%u appended_u16=%u", n,
                   *(const uint32_t*)((const uint8_t*)record + 4), *(const uint16_t*)((const uint8_t*)record + 16),
                   record_display_rank(record));
    return result;
}

// ---- C20 ----------------------------------------------------------------------------------------------------------
ArchiveFn g_member_tail = nullptr;  // 0x510B50, the call target that was replaced
volatile LONG g_member_count = 0;

void* __cdecl hook_member_tail(void* archive, void* tail) {
    bool converted;
    void* result = member_tail_write(archive, writing_to_client(), &converted,
                                     [&]() { return g_member_tail(archive, tail); });
    LONG n;
    if (converted && should_log(&g_member_count, &n)) log_printf("match_member: member #%ld inserted u32 x4 (zeros)", n);
    return result;
}

// ---- C21 ----------------------------------------------------------------------------------------------------------
WriteFn g_match_fee = nullptr;
volatile LONG g_fee_count = 0;

int __fastcall hook_match_fee(void* packet, void*, void* archive) {
    bool converted;
    const int result = match_fee_write(packet, archive, writing_to_client(), &converted,
                                       [&]() { return g_match_fee(packet, nullptr, archive); });
    LONG n;
    if (converted && should_log(&g_fee_count, &n))
        log_printf("match_fee: #%ld match=%u fee=%u appended_u8=%u", n, *(const uint32_t*)((const uint8_t*)packet + 20),
                   *(const uint32_t*)((const uint8_t*)packet + 24), (unsigned)codec::race::kMatchFeeAutoAccept);
    return result;
}

// ---- C16 ----------------------------------------------------------------------------------------------------------
ArchiveFn g_npc_joblist = nullptr;  // 0x531F20, the call target that was replaced
volatile LONG g_npc_count = 0;

void* __cdecl hook_npc_joblist(void* archive, void* list) {
    bool converted;
    void* result = npc_joblist_write(archive, list, writing_to_client(), &converted,
                                     [&]() { return g_npc_joblist(archive, list); });
    LONG n;
    if (converted && should_log(&g_npc_count, &n))
        log_printf("npc: entry #%ld kind=%u inserted 6 bytes", n, ((const uint8_t*)list - kNpcEntryJobList)[kNpcEntryKind]);
    return result;
}

// ---- D05 ----------------------------------------------------------------------------------------------------------
WriteFn g_destination = nullptr;
volatile LONG g_destination_count = 0;

int __fastcall hook_destination(void* object, void*, void* archive) {
    bool converted;
    const int result = destination_write(object, archive, writing_to_client(), &converted,
                                         [&]() { return g_destination(object, nullptr, archive); });
    LONG n;
    if (converted && should_log(&g_destination_count, &n))
        log_printf("destination: item #%ld id=%u appended u16 0", n, *(const uint32_t*)((const uint8_t*)object + 12));
    return result;
}

}  // namespace

bool install_race(const Features& f) {
    bool ok = true;
    if (f.race_result) {
        ok = expect(kResultRecordCall) && ok;
        ok = detour(kResultRecordWrite, (ArchiveFn)hook_result_record, &g_record) && ok;
    }
    if (f.match_member) {
        ok = expect(kMemberWrite) && ok;
        ok = replace_call(kMemberTailCall, kMemberTailWrite, (void*)hook_member_tail, (void**)&g_member_tail) && ok;
    }
    if (f.match_fee) {
        ok = expect(kMatchFeeSlot) && ok;
        ok = detour(kMatchFeeWrite, (WriteFn)hook_match_fee, &g_match_fee) && ok;
    }
    if (f.npc) ok = replace_call(kNpcJobListCall, kNpcJobListWrite, (void*)hook_npc_joblist, (void**)&g_npc_joblist) && ok;
    if (f.destination) {
        ok = expect(kDestinationSlot) && ok;
        ok = detour(kDestinationWrite, (WriteFn)hook_destination, &g_destination) && ok;
    }
    return ok;
}

}  // namespace ra
}  // namespace rc627

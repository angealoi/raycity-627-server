// Part of gs_image_test.cpp (included there): round 13 on the mapped GameServer image with the patches of the DLL
// applied (specs-20261125\native-round13-luckyjackpot.md).
//   luckyjackpot   the patched judge 0x4F3070 is EXECUTED on a fake BonusEventSystem (a real critical section at
//                  +0xEC, as the judge takes the server's read / write lock): per grade the first call answers 1 and
//                  sets the flag of that grade only, the next ones answer 0. The same through the DLL's wrapper that
//                  the handler's call at 0x6E369C now reaches (log line). The block 0x4F2F4C..0x4F2F8D of the event
//                  state function ("the event starts") is executed and clears the three flags; after it the first
//                  roll wins again.
// Uses r12::read_log / r12::log_has (gs_image_round12.inc).
#include "../src/gs/hook_table_luckyjackpot.h"
#include "../src/gs/wire_luckyjackpot.h"

namespace r13 {

namespace lj = rc627::gs;

typedef int(__fastcall * JudgeFn)(void* self, void* edx, uint32_t grade);

// Runs the server code at 0x4F2F4C with [ebp-40h] = the system, as in 0x4F2EC0; 0x4F2F8E is `ret` meanwhile.
__declspec(naked) static void __cdecl run_event_start_block(void* /*system*/) {
    __asm {
        push ebp
        mov ebp, esp
        sub esp, 0x80
        mov eax, [ebp + 8]
        mov dword ptr [ebp - 0x40], eax
        mov eax, 0x4F2F4C
        call eax
        mov esp, ebp
        pop ebp
        ret
    }
}

static void test_luckyjackpot(size_t log_start) {
    // the three tests are `jz` now, everything around them is as in the file; the call goes into the DLL
    CHECK(*(unsigned char*)0x4F30BF == 0x74 && *(unsigned char*)0x4F30E3 == 0x74 && *(unsigned char*)0x4F3107 == 0x74);
    CHECK(*(unsigned char*)0x4F30C0 == 0x14 && *(unsigned char*)0x4F30E4 == 0x14 && *(unsigned char*)0x4F3108 == 0x11);
    CHECK(memcmp((void*)lj::kLjGrade0Test.addr, lj::kLjGrade0Test.bytes, lj::kLjGrade0Test.len - 2) == 0);
    CHECK(memcmp((void*)lj::kLjGrade1Test.addr, lj::kLjGrade1Test.bytes, lj::kLjGrade1Test.len - 2) == 0);
    CHECK(memcmp((void*)lj::kLjGrade2Test.addr, lj::kLjGrade2Test.bytes, lj::kLjGrade2Test.len - 2) == 0);
    CHECK(memcmp((void*)lj::kLjSetFlags.addr, lj::kLjSetFlags.bytes, lj::kLjSetFlags.len) == 0);
    CHECK(memcmp((void*)lj::kLjEventStartClear.addr, lj::kLjEventStartClear.bytes, lj::kLjEventStartClear.len) == 0);
    CHECK(*(unsigned char*)0x6E369C == 0xE8 && in_dll(call_target(0x6E369C)));

    unsigned char* sys = (unsigned char*)calloc(1, 0x400);
    InitializeCriticalSection((CRITICAL_SECTION*)(sys + 0xEC));
    CHECK(sizeof(CRITICAL_SECTION) == 0x18);  // the spin flag of the server's lock follows it at +18h
    const JudgeFn judge = (JudgeFn)0x4F3070;
    const JudgeFn through_dll = (JudgeFn)call_target(0x6E369C);

    // the judge itself; the caller pushes edx with only dl set
    for (uint32_t g = 0; g < 3; g++) {
        const uint32_t flag = (uint32_t)lj::lucky_jackpot_flag(g);
        CHECK(sys[flag] == 0);
        CHECK((judge(sys, nullptr, 0xABCDEF00u | g) & 0xFF) == 1);
        CHECK(sys[flag] == 1);
        for (uint32_t other = g + 1; other < 3; other++) CHECK(sys[lj::lucky_jackpot_flag(other)] == 0);
        CHECK((judge(sys, nullptr, g) & 0xFF) == 0 && (judge(sys, nullptr, g) & 0xFF) == 0);
        CHECK(sys[flag] == 1);
    }
    // the locks are free again: readers 0, spin flag 0, nobody waits, the critical section can be taken
    CHECK(*(uint32_t*)(sys + 0xEC + 0x20) == 0 && *(uint32_t*)(sys + 0xEC + 0x18) == 0 && sys[0xEC + 0x1C] == 0);
    CHECK(TryEnterCriticalSection((CRITICAL_SECTION*)(sys + 0xEC)) != 0);
    CHECK(((CRITICAL_SECTION*)(sys + 0xEC))->RecursionCount == 1);
    LeaveCriticalSection((CRITICAL_SECTION*)(sys + 0xEC));
    // a grade without a flag: 1, nothing written (580 behaviour, unchanged)
    unsigned char before[0x400];
    memcpy(before, sys, sizeof(before));
    CHECK((judge(sys, nullptr, 3) & 0xFF) == 1 && (judge(sys, nullptr, 0xFF) & 0xFF) == 1);
    CHECK(memcmp(before + 0x110, sys + 0x110, 0x400 - 0x110) == 0);

    // "the event starts": the server's own block clears the three flags and nothing else of the state
    static const unsigned char ret = 0xC3;
    unsigned char saved;
    memcpy(&saved, (void*)0x4F2F8E, 1);
    sys[0x120] = 0;
    sys[0x124] = 0x5A;
    plant(0x4F2F8E, &ret, 1);
    run_event_start_block(sys);
    plant(0x4F2F8E, &saved, 1);
    CHECK(saved == 0x8B);
    CHECK(sys[0x121] == 0 && sys[0x122] == 0 && sys[0x123] == 0 && sys[0x120] == 0 && sys[0x124] == 0x5A);
    CHECK(*(uint32_t*)(sys + 0xEC + 0x20) == 0 && *(uint32_t*)(sys + 0xEC + 0x18) == 0 && sys[0xEC + 0x1C] == 0);

    // the next event, through the wrapper the handler calls: first roll of a grade 1, then 0
    CHECK((through_dll(sys, nullptr, 0x11111100u | 2) & 0xFF) == 1 && sys[0x121] == 1);
    CHECK((through_dll(sys, nullptr, 2) & 0xFF) == 0);
    CHECK((through_dll(sys, nullptr, 0) & 0xFF) == 1 && sys[0x123] == 1 && sys[0x122] == 0);
    CHECK((through_dll(sys, nullptr, 0) & 0xFF) == 0);
    CHECK((through_dll(sys, nullptr, 7) & 0xFF) == 1);
    CHECK(sys[0x122] == 0);

    char* log = r12::read_log(log_start);
    CHECK(r12::log_has(log, "luckyjackpot: jackpot judge 0x4F3070 turned round at 3 tests"));
    CHECK(r12::log_has(log, "items 12717 / 12765 / 14260"));
    CHECK(r12::log_has(log, "luckyjackpot: jackpot #1 accepted: combo grade 2, item 14260"));
    CHECK(r12::log_has(log, "luckyjackpot: jackpot #2 accepted: combo grade 0, item 12717"));
    CHECK(!r12::log_has(log, "luckyjackpot: jackpot #3"));
    CHECK(r12::log_has(log, "luckyjackpot: WARNING jackpot roll with grade byte 7"));
    free(log);
    DeleteCriticalSection((CRITICAL_SECTION*)(sys + 0xEC));
    free(sys);
}

}  // namespace r13

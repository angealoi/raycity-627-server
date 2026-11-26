// rc627gs area "luckyjackpot" (round 13, specs-20261125\lucky-rain-event-visual.md 4.2 "choice A"). No JS prototype;
// nothing of this has been run against a live client.
//
// While the lucky rain event is on, eating a lucky spot rolls a column of the item table 0x8FDB78 for the combo grade
// of the request: column 1 = event dice (5 / 10 / 15 %), column 2 = jackpot (0.01 / 0.1 / 1 %: item 12717 / 12765 /
// 14260 and a chat line for everybody). A jackpot roll is passed to the judge 0x4F3070, and in 580 the judge answers
// 1 only when the flag of the grade is 1 already, while nothing but the judge itself ever sets a flag: the jackpot
// can never be given (read from the EXE, hook_table_luckyjackpot.h).
//
// ARBITRARY RULE. The 627 server's own rule is not known. What the 580 code looks like it was meant to do is taken:
// per lucky rain event (the flags are cleared by the server itself when the event starts, 0x4F2F68) the FIRST jackpot
// roll of each combo grade wins, every later jackpot roll of that grade in the same event gives nothing (column 0,
// as in 580 for a refused jackpot: not the dice either). Probabilities, items and the money rule are untouched.
//
//   lucky_jackpot   0x4F30BF, 0x4F30E3, 0x4F3107: `jnz` (75) -> `jz` (74), the test of the flag turned round.
//                   0x6E369C: the handler's call of the judge goes through the DLL, only to write a log line when
//                   a jackpot is accepted (at most three per event).
// Two requests that roll the jackpot of one grade at the same moment can both win: the judge drops its read lock
// before it takes the write lock (580 code, unchanged).
// A grade byte above 2 (the client sends 0..2) has no flag: the judge answers 1 for it, as in 580; the table reads of
// the handler for such a grade are outside this area.
#include "../common/log.h"
#include "gs.h"
#include "hook_table_luckyjackpot.h"
#include "wire_luckyjackpot.h"

namespace rc627 {
namespace gs {
namespace {

volatile LONG g_accepted = 0, g_odd_grade = 0;

// The judge: thiscall(ecx, grade) retn 4, answer in al. The caller pushes edx with the grade in dl.
typedef int(__fastcall* JudgeFn)(void* self, void* edx, uint32_t grade);

int __fastcall hook_judge(void* self, void* edx, uint32_t pushed) {
    const uint32_t grade = pushed & 0xFF;
    const int answer = ((JudgeFn)kLjJudge.addr)(self, edx, pushed) & 0xFF;
    if (grade >= kLuckyGrades) {
        if (InterlockedIncrement(&g_odd_grade) <= 5)
            log_printf("luckyjackpot: WARNING jackpot roll with grade byte %u (the client sends 0..2): the server has "
                       "no flag for it, judge answer %d as in 580 (logged 5 times)",
                       (unsigned)grade, answer);
    } else if (answer) {
        const uint32_t item = ((const uint32_t*)kLjItemTable.addr)[grade * 3 + kLuckyJackpotColumn];
        log_printf("luckyjackpot: jackpot #%ld accepted: combo grade %u, item %u, first jackpot roll of this grade in "
                   "this lucky rain event (arbitrary rule); the handler now gives the item and sends the notice",
                   InterlockedIncrement(&g_accepted), (unsigned)grade, (unsigned)item);
    }
    return answer;
}

}  // namespace

// Switch of this area (development only): lucky_jackpot.
bool install_luckyjackpot() {
    // everything the rule stands on is checked, also with the switch off: the judge, its three tests and what
    // follows them, the place that sets the flags, the clear at the start of an event, the caller, the item table
    bool ok = expect(kLjJudge) && expect(kLjGrade0Test) && expect(kLjGrade0Zero) && expect(kLjGrade1Test) &&
              expect(kLjGrade1Zero) && expect(kLjGrade2Test) && expect(kLjGrade2Zero) && expect(kLjSetFlags) &&
              expect(kLjAnswerOne) && expect(kLjEventStartClear) && expect(kLjCallArgs) && expect(kLjJudgeCall) &&
              expect(kLjCallResult) && expect(kLjItemTable);
    if (ok && (*(const uint32_t*)(kLjCallArgs.bytes + 8) != kBonusEventSystem ||
               *(const uint32_t*)(kLjGrade0Test.bytes + 3) != lucky_jackpot_flag(0) ||
               *(const uint32_t*)(kLjGrade1Test.bytes + 3) != lucky_jackpot_flag(1) ||
               *(const uint32_t*)(kLjGrade2Test.bytes + 3) != lucky_jackpot_flag(2) ||
               kLuckyRainActive != kBonusEventSystem + kLuckyRainOn)) {
        log_printf("luckyjackpot: the table and wire_luckyjackpot.h disagree about an offset");
        ok = false;
    }
    if (!ok) return false;
    if (!dev_switch(L"lucky_jackpot")) return true;

    static const uint8_t jnz = 0x75, jz = 0x74;
    // the opcode of the conditional jump is the last but one byte of each test site
    ok = patch_bytes("lucky_jackpot_grade0(0x4F30BF)", kLjGrade0Test.addr + kLjGrade0Test.len - 2, &jnz, &jz, 1) && ok;
    ok = patch_bytes("lucky_jackpot_grade1(0x4F30E3)", kLjGrade1Test.addr + kLjGrade1Test.len - 2, &jnz, &jz, 1) && ok;
    ok = patch_bytes("lucky_jackpot_grade2(0x4F3107)", kLjGrade2Test.addr + kLjGrade2Test.len - 2, &jnz, &jz, 1) && ok;
    ok = call_replace("lucky_jackpot_judge(0x6E369C)", kLjJudgeCall.addr, kLjJudge.addr, (void*)hook_judge, nullptr) && ok;
    if (ok) {
        const uint32_t* items = (const uint32_t*)kLjItemTable.addr;
        log_printf("luckyjackpot: jackpot judge 0x4F3070 turned round at 3 tests (580: the jackpot could never be "
                   "given). ARBITRARY rule: per lucky rain event the first jackpot roll of each combo grade wins "
                   "(items %u / %u / %u); the server clears the three flags when an event starts",
                   (unsigned)items[2], (unsigned)items[5], (unsigned)items[8]);
    }
    return ok;
}

}  // namespace gs
}  // namespace rc627

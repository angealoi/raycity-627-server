// Area "defguard" (round 9): the "seen before" set and the bytes of the original EXE the two stubs rely on.
#include "../src/gs/hook_table_defguard.h"
#include "../src/gs/wire_defguard.h"
#include "gs_tests_stage3.h"

using namespace rc627::gs;

RC627_TEST(defguard_seen_ids) {
    SeenIds seen;
    CHECK(seen.note(0x6DEAD0, 6001) == 1 && seen.note(0x6DEAD0, 6001) == 0);
    CHECK(seen.note(0x6E4C80, 6001) == 1);  // the same id at the other place is its own line
    CHECK(seen.note(0x6DEAD0, 0) == 1 && seen.note(0x6DEAD0, 0) == 0);
    for (uint32_t i = 0; seen.count < kSeenIdsMax; i++) CHECK(seen.note(1, 100 + i) == 1);
    CHECK(seen.note(1, 5000) == 2);  // the first that does not fit: one line saying so
    CHECK(seen.note(1, 5001) == 0 && seen.note(1, 5000) == 0 && seen.dropped == 3);
    CHECK(seen.note(0x6DEAD0, 6001) == 0);  // the listed ones are still known
}

RC627_TEST(defguard_exe_bytes) {
    if (!rc627_test_exe()) { printf("gs_tests: no GameServer.exe given, defguard EXE byte test skipped\n"); return; }
    using namespace stage3;
    const Site* sites[] = {&kDealerHasQuestNext, &kDealerHasQuestLookup, &kDealerHasQuestAssert, &kDealerHasQuestResume,
                           &kDealerQuestsNext,   &kDealerQuestsLookup,   &kDealerQuestsUse,      &kDealerQuestsResume};
    for (const Site* s : sites) CHECK(exe_is((uint32_t)s->addr, s->bytes, s->len));
    // the patched bytes end where the next instruction starts
    CHECK(kDealerHasQuestAssert.addr + kDealerHasQuestAssert.len == kDealerHasQuestResume.addr);
    CHECK(kDealerQuestsUse.addr + kDealerQuestsUse.len == kDealerQuestsResume.addr);
    // conventions: the lookup pops its one argument, so nothing is on the stack where the stubs are entered
    CHECK(exe_ret(0x6A0438, 4));   // quest definition lookup (id)
    CHECK(exe_ret(0x6DEB5A, 4));   // "has a quest" (connection)
    CHECK(exe_ret(0x6E52EE, 8));   // handler (connection, packet)
    CHECK(exe_ret(0x6AB8D3, 12));  // the test 0x6AB5F0 behind the resume address (definition, connection, 0)
    // 0x6DEAD0: the loop head tests the index against the count and leaves with al = 0
    static const uint8_t head[] = {0x8B, 0x55, 0xF8, 0x3B, 0x55, 0xFC, 0x73, 0x48};  // mov edx,[ebp-8] / cmp / jae 6DEB55
    static const uint8_t none[] = {0x32, 0xC0, 0x8B, 0xE5, 0x5D, 0xC2, 0x04, 0x00};
    CHECK(exe_is(0x6DEB05, head) && exe_is(0x6DEB55, none));
    // its only caller is 0x6E446A
    static const uint8_t caller[] = {0xE8, 0x61, 0xA6, 0xFF, 0xFF};
    CHECK(exe_is(0x6E446A, caller));
    // 0x6E4C80: the loop head ends at 0x6E4E21, where the lock taken before the loop is released
    static const uint8_t list_head[] = {0x8B, 0x55, 0xD8, 0x3B, 0x95, 0x6C, 0xFF, 0xFF, 0xFF, 0x74, 0x6D};
    CHECK(exe_is(0x6E4DA9, list_head));
    // the three ways back into the loop all go to the "next" anchor: jmp 6E4D94 at 6E4DDC, 6E4DF3, 6E4E1C
    static const uint8_t back1[] = {0xEB, 0xB6}, back2[] = {0xEB, 0x9F}, back3[] = {0xE9, 0x73, 0xFF, 0xFF, 0xFF};
    CHECK(exe_is(0x6E4DDC, back1) && exe_is(0x6E4DF3, back2) && exe_is(0x6E4E1C, back3));
    // what the first loop collects is the id of the definition (0x69CDB0 stores *argument), so the second loop's
    // lookup at 0x6E4EE7 only sees ids that have a definition
    static const uint8_t collect[] = {0x8B, 0x55, 0xD4, 0x52, 0x8D, 0x4D, 0xEC, 0xE8, 0x94, 0x7F, 0xFB, 0xFF};
    static const uint8_t store[] = {0x8B, 0x4D, 0x08, 0x8B, 0x11, 0x89, 0x10};  // mov ecx,[ebp+8] / mov edx,[ecx] / mov [eax],edx
    CHECK(exe_is(0x6E4E10, collect) && exe_is(0x69CDDF, store));
}

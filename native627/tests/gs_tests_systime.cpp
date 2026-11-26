// Area "systime" (rc627gs) and the switch system_time of rc627aa: the `call [SetSystemTime]` sites of the Center link
// in the original EXEs, the import slot behind them, that the slot is called from nowhere else, and the six
// replacement bytes run (argument popped, eax = 1).
#include "../src/gs/hook_table_systime.h"
#include "../src/gs/wire_systime.h"
#include "gs_tests_pe.h"

using namespace rc627;
using namespace rc627::gs;

RC627_TEST(systime_replacement_runs) {
    // pop eax / xor eax,eax / inc eax / nop / nop: the one pushed argument is gone and the result reads TRUE
    CHECK(sizeof(kSetSystemTimeReplacement) == 6);
    CHECK(pe_test::run_call_replacement(kSetSystemTimeReplacement) == 1);
    // the test routine does see an imbalance: six nops leave the argument on the stack (4 bytes)
    static const uint8_t nops[6] = {0x90, 0x90, 0x90, 0x90, 0x90, 0x90};
    CHECK((pe_test::run_call_replacement(nops) >> 8) == 4);
    static const uint8_t call[6] = {0xFF, 0x15, 0xAC, 0x20, 0x8D, 0x00};
    CHECK(is_import_call(call, 6, 0x8D20AC) && !is_import_call(call, 6, 0x8D20A8) && !is_import_call(call, 5, 0x8D20AC));
}

RC627_TEST(systime_gs_exe_bytes) {
    if (!rc627_test_exe()) { printf("gs_tests: no GameServer.exe given, SetSystemTime byte test skipped\n"); return; }
    const pe_test::Pe gs = pe_test::load(rc627_test_exe());
    CHECK(gs.ok());
    CHECK(gs.import_at(0x8D20AC) == "KERNEL32.dll!SetSystemTime");
    const std::vector<uint32_t> calls = gs.import_calls(0x8D20AC);
    CHECK(calls.size() == 2 && calls[0] == kSetSystemTimeHello.addr && calls[1] == kSetSystemTimeSync.addr);
    CHECK(gs.is((uint32_t)kSetSystemTimeHello.addr, kSetSystemTimeHello.bytes, kSetSystemTimeHello.len));
    CHECK(gs.is((uint32_t)kSetSystemTimeSync.addr, kSetSystemTimeSync.bytes, kSetSystemTimeSync.len));
    // exactly one push in front of each call: mov ecx,[ebp-4] / add ecx,N / push ecx
    CHECK(gs.is((uint32_t)kSetSystemTimeHelloPush.addr, kSetSystemTimeHelloPush.bytes, kSetSystemTimeHelloPush.len));
    CHECK(gs.is((uint32_t)kSetSystemTimeSyncPush.addr, kSetSystemTimeSyncPush.bytes, kSetSystemTimeSyncPush.len));
    CHECK(kSetSystemTimeHelloPush.addr + kSetSystemTimeHelloPush.len == kSetSystemTimeHello.addr);
    CHECK(kSetSystemTimeSyncPush.addr + kSetSystemTimeSyncPush.len == kSetSystemTimeSync.addr);
    // what follows does not use the call result: mov edx,[ebp-4] (hello) / cmp dword [ebp+8],0 (sync)
    static const uint8_t after_hello[] = {0x8B, 0x55, 0xFC, 0x8B, 0x42, 0x2C}, after_sync[] = {0x83, 0x7D, 0x08, 0x00};
    CHECK(gs.is(0x51FDF4, after_hello) && gs.is(0x51FF4C, after_sync));
}

RC627_TEST(systime_aa_exe_bytes) {
    const std::string path = pe_test::auction_agent_path();
    const pe_test::Pe aa = pe_test::load(path);
    if (!aa.ok()) { printf("gs_tests: AuctionAgent.exe not found, its SetSystemTime byte test skipped\n"); return; }
    CHECK(aa.import_at(0x69B010) == "KERNEL32.dll!SetSystemTime");
    const std::vector<uint32_t> calls = aa.import_calls(0x69B010);
    CHECK(calls.size() == 3 && calls[0] == 0x4023FD && calls[1] == 0x40242A && calls[2] == 0x402536);
    // the push in front of each (rc627aa kSetSystemTimePushes): add eax,1Ch / push eax; add edx,1Ch / push edx;
    // add ecx,14h / push ecx
    static const uint8_t p1[] = {0x83, 0xC0, 0x1C, 0x50}, p2[] = {0x83, 0xC2, 0x1C, 0x52}, p3[] = {0x83, 0xC1, 0x14, 0x51};
    CHECK(aa.is(0x4023F9, p1) && aa.is(0x402426, p2) && aa.is(0x402532, p3));
    // after the calls: mov ecx,[ebp-4] / mov eax,[ebp-38h] / cmp dword [ebp+8],0  (eax is not read before it is set)
    static const uint8_t a1[] = {0x8B, 0x4D, 0xFC}, a2[] = {0x8B, 0x45, 0xC8}, a3[] = {0x83, 0x7D, 0x08, 0x00};
    CHECK(aa.is(0x402403, a1) && aa.is(0x402430, a2) && aa.is(0x40253C, a3));
}

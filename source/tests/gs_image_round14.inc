// Part of gs_image_test.cpp (included there): round 14 on the mapped GameServer image with the patches of the DLL
// applied (specs-20261125\native-round14-pcbang-nw.md). The image runs with the defaults: pcbang_nw=1,
// pcbang_nw_inventory=1.
//   enter      the replaced call at 0x55D5C9 is called like the event handler calls it. A PC room session: the
//              server's own 0x5A9460 is EXECUTED (PcUserInPcBang through the EXE's operator new, queue and
//              destructor; the lock functions 0x73E480 / 0x73E510 and the event post 0x7652B0 are replaced by
//              recorders), the NW flag at +10B8h is set inside the lock, the event 2F1F0011h is posted once, then
//              the refresh runs. A second entry sends the packet again and posts nothing. A plain session: nothing.
//              A plain session with the flag left set: 0x5A9460(0, 0).
//   nw entry   the server's 0x657590 is EXECUTED for the three effects (list lock and push_back replaced) and the
//              entries it builds are handed to the patched tick loop: all three go to "next entry", the same
//              effects with a row IDX or a start tick go to the database write.
//   inventory  with pcbang_nw_inventory at its default the two calls of 0x5A9030 are the server's own.
// Uses cm:: (gs_image_car_mission.inc), r11:: (gs_image_round11.inc), r12::read_log / log_has.
#include "../src/gs/wire_pcbang.h"

namespace r14 {

static int g_locks = 0, g_unlocks = 0, g_posts = 0;
static void* g_lock_object = nullptr;
static void* g_unlock_object = nullptr;
static int g_flag_at_lock = -1, g_flag_at_unlock = -1, g_allocs_at_lock = -1;
static unsigned char* g_conn = nullptr;
static void* g_post_conn = nullptr;
static uint32_t g_post_args[3];
static int g_locks_at_post = -1, g_unlocks_at_post = -1;

// stands for 0x73E480 / 0x73E510: thiscall(ecx = lock), plain ret
static void __fastcall fake_lock(void* lock, void*) {
    g_locks++;
    g_lock_object = lock;
    g_flag_at_lock = g_conn ? g_conn[0x10B8] : -1;
    g_allocs_at_lock = g_allocs;
}
static void __fastcall fake_unlock(void* lock, void*) {
    g_unlocks++;
    g_unlock_object = lock;
    g_flag_at_unlock = g_conn ? g_conn[0x10B8] : -1;
}
// stands for 0x7652B0: thiscall(ecx = session, event, argument, packet) retn 0Ch
static void __fastcall fake_post(void* conn, void*, uint32_t event, uint32_t argument, uint32_t packet) {
    g_posts++;
    g_post_conn = conn;
    g_post_args[0] = event;
    g_post_args[1] = argument;
    g_post_args[2] = packet;
    g_locks_at_post = g_locks;
    g_unlocks_at_post = g_unlocks;
}

static void reset_counters() {
    r11::g_refreshes = 0;
    g_allocs = g_frees = 0;
    r11::g_esp_delta = 0x7FFFFFFF;
    r11::g_state_dtors = 0;
    memset(r11::g_state_copy, 0xEE, sizeof(r11::g_state_copy));
    g_locks = g_unlocks = g_posts = 0;
    g_flag_at_lock = g_flag_at_unlock = g_allocs_at_lock = -1;
    g_lock_object = g_unlock_object = g_post_conn = nullptr;
    r11::g_allocs_at_refresh = -1;
}

// the PcUserInPcBang the server destroyed last: state byte and minutes
static bool state_packet_is(unsigned char state, uint32_t minutes) {
    uint32_t vtbl, got;
    memcpy(&vtbl, r11::g_state_copy, 4);
    memcpy(&got, r11::g_state_copy + 24, 4);
    return r11::g_state_dtors == 1 && vtbl == 0x8DB384 && r11::g_state_copy[20] == state && got == minutes;
}

static void test_enter_nw() {
    void* hook = call_target(0x55D5C9);
    CHECK(*(unsigned char*)0x55D5C9 == 0xE8 && in_dll(hook));
    CHECK(*(unsigned char*)0x55D5BF == 0x6A && *(unsigned char*)0x55D5CE == 0x8B);
    // the other callers of 0x656930 still call the server's function (session end shown here)
    CHECK(call_target(0x55235C) == (void*)0x656930 && call_target(0x656823) == (void*)0x656930);
    // 0x5A9460 itself is not patched, and its two 580 callers still reach it
    static const unsigned char prologue[9] = {0x55, 0x8B, 0xEC, 0x83, 0xEC, 0x38, 0x89, 0x4D, 0xC8};
    CHECK(memcmp((void*)0x5A9460, prologue, sizeof(prologue)) == 0);
    CHECK(call_target(0x5903C9) == (void*)0x5A9460 && call_target(0x71A782) == (void*)0x5A9460);

    cm::Saved s_refresh, s_lock, s_unlock, s_post;
    cm::jump_stub(&s_refresh, 0x656930, (void*)r11::fake_refresh);
    cm::jump_stub(&s_lock, 0x73E480, (void*)fake_lock);
    cm::jump_stub(&s_unlock, 0x73E510, (void*)fake_unlock);
    cm::jump_stub(&s_post, 0x7652B0, (void*)fake_post);
    CHECK(*(void**)0x8DB384 == (void*)0x434920);
    *(void**)0x8DB384 = (void*)r11::spy_state_dtor;
    unsigned char* conn = (unsigned char*)calloc(1, 0x1200);  // +1Ch (state) = 0: the queue only consumes its reference
    g_conn = conn;
    put32at(conn, 0x8EA9A4);
    put32at(conn + 0xAA4, 12579);
    memcpy(conn + 0x9CC, (void*)0x8EA99C, 4);  // as the constructor 0x54F532 leaves the three values
    memcpy(conn + 0x9D0, (void*)0x8EA998, 4);
    memcpy(conn + 0x9D4, (void*)0x8EA998, 4);

    // not a PC room: nothing is sent, nothing is locked or posted, the refresh runs with the caller's arguments
    reset_counters();
    CHECK(r11::call_this2(hook, conn, 0, 0) == 0x1234);
    CHECK(r11::g_esp_delta == 0 && r11::g_regs[0] == 0x0B0B0B0B && r11::g_regs[1] == 0x0D0D0D0D);
    CHECK(r11::g_refreshes == 1 && r11::g_refresh_conn == conn && r11::g_refresh_args[0] == 0 && r11::g_refresh_args[1] == 0);
    CHECK(g_allocs == 0 && g_frees == 0 && g_locks == 0 && g_unlocks == 0 && g_posts == 0 && conn[0x10B8] == 0);

    // PC room: 0x5A9460(1, 1440) - the packet, the flag inside the lock of +1090h, the event, then the refresh
    conn[0x940] = 1;
    reset_counters();
    CHECK(r11::call_this2(hook, conn, 7, 0) == 0x1234);
    CHECK(r11::g_esp_delta == 0 && r11::g_regs[0] == 0x0B0B0B0B && r11::g_regs[1] == 0x0D0D0D0D);
    CHECK(r11::g_refreshes == 1 && r11::g_refresh_args[0] == 7 && r11::g_refresh_args[1] == 0);
    CHECK(g_allocs == 1 && g_last_alloc_size == 0x1C && r11::g_allocs_at_refresh == 1);  // built before the refresh
    CHECK(g_frees == 1 && g_last_free == g_last_alloc);                                  // destroyed once, by the EXE
    CHECK(state_packet_is(1, 1440));
    CHECK(g_locks == 1 && g_unlocks == 1 && g_lock_object == conn + 0x1090 && g_unlock_object == conn + 0x1090);
    CHECK(g_flag_at_lock == 0 && g_flag_at_unlock == 1 && g_allocs_at_lock == 1);  // packet first, then the flag
    CHECK(conn[0x10B8] == 1);
    CHECK(g_posts == 1 && g_post_conn == conn && g_post_args[0] == 0x2F1F0011 && g_post_args[1] == 0 && g_post_args[2] == 0);
    CHECK(g_locks_at_post == 1 && g_unlocks_at_post == 1);  // posted after the lock was left
    CHECK(conn[0x940] == 1 && conn[0x10B9] == 0 && conn[0x10B7] == 0);

    // the next entry of the same session (channel change): the packet again, the flag stays, no second event
    reset_counters();
    CHECK(r11::call_this2(hook, conn, 0, 0) == 0x1234);
    CHECK(r11::g_esp_delta == 0 && r11::g_refreshes == 1 && g_allocs == 1 && g_frees == 1 && state_packet_is(1, 1440));
    CHECK(g_locks == 1 && g_unlocks == 1 && g_flag_at_lock == 1 && conn[0x10B8] == 1 && g_posts == 0);

    // a session that is no PC room but carries the flag (not expected): 0x5A9460(0, 0)
    conn[0x940] = 0;
    reset_counters();
    CHECK(r11::call_this2(hook, conn, 0, 0) == 0x1234);
    CHECK(r11::g_esp_delta == 0 && r11::g_refreshes == 1 && g_allocs == 1 && g_frees == 1 && state_packet_is(0, 0));
    CHECK(g_locks == 1 && g_unlocks == 1 && conn[0x10B8] == 0);
    CHECK(g_posts == 1 && g_post_args[0] == 0x2F1F0011);
    // and after that it is a plain session again
    reset_counters();
    CHECK(r11::call_this2(hook, conn, 0, 0) == 0x1234);
    CHECK(r11::g_refreshes == 1 && g_allocs == 0 && g_locks == 0 && g_posts == 0 && conn[0x10B8] == 0);

    *(void**)0x8DB384 = (void*)0x434920;
    g_conn = nullptr;
    free(conn);
    cm::restore(&s_refresh);
    cm::restore(&s_lock);
    cm::restore(&s_unlock);
    cm::restore(&s_post);
}

// ---- the entries 0x657590 appends, through the patched tick loop -------------------------------------------------------
static int g_list_locks = 0, g_list_unlocks = 0;
static void* g_list_lock_object = nullptr;
// stand for 0x73E280 / 0x73E2C0: thiscall(ecx = lock), plain ret
static void __fastcall fake_list_lock(void* lock, void*) { g_list_locks++; g_list_lock_object = lock; }
static void __fastcall fake_list_unlock(void*, void*) { g_list_unlocks++; }

typedef void(__fastcall * AppendFn)(void* conn, void* edx, uint32_t effect, float value);  // 0x657590, retn 8

static void test_nw_entries() {
    cm::Saved s_push, s_lock, s_unlock, s_next, s_write;
    cm::jump_stub(&s_push, 0x5EB020, (void*)r11::fake_push_back);
    cm::jump_stub(&s_lock, 0x73E280, (void*)fake_list_lock);
    cm::jump_stub(&s_unlock, 0x73E2C0, (void*)fake_list_unlock);
    static const unsigned char next_code[6] = {0xB8, 0x01, 0x00, 0x00, 0x00, 0xC3};   // "next entry"
    static const unsigned char write_code[6] = {0xB8, 0x02, 0x00, 0x00, 0x00, 0xC3};  // "database write"
    cm::stub(&s_next, 0x65699C, next_code, sizeof(next_code));
    cm::stub(&s_write, 0x656A2E, write_code, sizeof(write_code));

    static unsigned char session[0x1200];
    memset(session, 0, sizeof(session));
    float user_exp, twice;
    memcpy(&user_exp, (void*)0x8EA99C, 4);
    memcpy(&twice, (void*)0x8EA998, 4);
    CHECK(user_exp == 130.001f && twice == 200.001f);
    static const uint16_t effects[3] = {1005, 1002, 1004};
    for (int i = 0; i < 3; i++) {
        const float value = i == 0 ? user_exp : twice;
        r11::g_pushes = 0;
        g_list_locks = g_list_unlocks = 0;
        memset(&r11::g_pushed, 0xEE, sizeof(r11::g_pushed));
        ((AppendFn)0x657590)(session, nullptr, 0xABCD0000u | effects[i], value);
        CHECK(r11::g_pushes == 1 && r11::g_push_list == session + 0xEBC);
        CHECK(g_list_locks == 1 && g_list_unlocks == 1 && g_list_lock_object == session + 0xEA4);
        const r11::UsingEntry& e = r11::g_pushed;
        CHECK(e.idx == 0 && e.skill == effects[i] && e.a == 0 && e.b == 0 && e.c == 36000);
        CHECK(e.p0 == value && e.p1 == 0.0f && e.p2 == 0.0f && e.p3 == 0.0f && e.start == 0);
        CHECK(rc627::gs::pcbang_nw_entry((uint32_t)e.idx, e.skill, e.start));
        // exactly this entry, in the tick loop of the next refresh / of the log-out
        r11::UsingEntry copy = e;
        r11::g_esp_delta = 0x7FFFFFFF;
        CHECK(r11::run_tick_test(&copy) == 1 && r11::g_esp_delta == 0);
        // the same effect as a stored charm: the IDX of its row, or a row with IDX 0 and the tick it was loaded at
        copy.idx = 13;
        CHECK(r11::run_tick_test(&copy) == 2 && r11::g_esp_delta == 0);
        copy.idx = 0;
        copy.start = 0x00ABCDEF;
        CHECK(r11::run_tick_test(&copy) == 2 && r11::g_esp_delta == 0);
        // what the mission success reads from it: the value at +14h (0x657620 copies the entry, 0x6709BB loads +14h)
        float read_back;
        memcpy(&read_back, (const unsigned char*)&e + 0x14, 4);
        CHECK(read_back == value);
    }
    // the shares of the specification's table from the values of this image
    CHECK(rc627::gs::charm_share_exp(100, user_exp) == 30 && rc627::gs::charm_share_exp(100, twice) == 100);
    CHECK(rc627::gs::charm_share_rain(164, twice) == 164 && rc627::gs::charm_share_exp(5, user_exp) == 2);

    cm::restore(&s_push);
    cm::restore(&s_lock);
    cm::restore(&s_unlock);
    cm::restore(&s_next);
    cm::restore(&s_write);
}

static void test_pcbang_nw(size_t log_start) {
    test_enter_nw();
    test_nw_entries();
    // pcbang_nw_inventory at its default: the two calls of 0x5A9030 are untouched
    CHECK(call_target(0x55DCF4) == (void*)0x5A9030 && call_target(0x5A96B6) == (void*)0x5A9030);
    static const unsigned char inv[9] = {0x55, 0x8B, 0xEC, 0x81, 0xEC, 0x18, 0x02, 0x00, 0x00};
    CHECK(memcmp((void*)0x5A9030, inv, sizeof(inv)) == 0);

    char* log = r12::read_log(log_start);
    CHECK(r12::log_has(log, "pcbang: pcbang_nw=1: a PC room session gets the NW PC room state by 0x5A9460"));
    CHECK(r12::log_has(log, "user exp 130.001%, car exp 200.001%, rain 200.001% of the reward"));
    CHECK(r12::log_has(log, "pcbang: NW PC room on #1 for character 12579 (0x5A9460(1, 1440 min)): mission success pays "
                            "user exp 130.001%, car exp 200.001%, rain 200.001%"));
    CHECK(r12::log_has(log, "pcbang: NW PC room still on #2 for character 12579"));
    CHECK(r12::log_has(log, "pcbang: WARNING NW PC room flag was set on a session that is no PC room (character 12579)"));
    CHECK(!r12::log_has(log, "pcbang_nw_inventory=0") && !r12::log_has(log, "pcbang_nw=0"));
    free(log);
}

}  // namespace r14

// Part of gs_image_test.cpp (included there): round 11b on the mapped GameServer image with the patches of the DLL
// applied (specs-20261125\native-round11b-fixes.md): the time limit of an eat item mission.
//   McTimeout    the handler 0x677230 is entered at its real address through the detour with its two stack arguments.
//                The 580 body behind the displaced prologue is replaced by "return 0x777 / ret 8". On a fake mission
//                object the hook must pass a mission without a kind 30 objective on, and for one with such an
//                objective call the server's failure 0x66C630 exactly as the McEvent handler does: under the mission
//                lock, (connection, 0, 0, copy of the empty string), callee pops 10h. The team lookup 0x66E0E0, the
//                string copy 0x41B9F0 and 0x66C630 itself are replaced by fakes with the callee conventions of the
//                originals (they need the server's team objects and string manager); the request is released by the
//                real 0x401CE0.
//   accept time  0x66CA70 is entered through the detour; the body is replaced by "return the dword at mission +656":
//                what the 580 code would see as the distance.
// Not executed here: the late item path of the McEvent hook (it needs the item id the McEvent reader keeps); its rule
// is the unit test round11b_time_rules and its failure call is the one executed below.
// Uses cm:: (gs_image_car_mission.inc).

namespace r11b {

static volatile int g_esp_delta = 0x7FFFFFFF;
static volatile uint32_t g_saved[2];

// thiscall(ecx = self, a, b) retn 8 through a frame that measures esp and keeps ebx / edi honest
__declspec(naked) static uint32_t __cdecl call_this2(uint32_t /*fn*/, void* /*self*/, void* /*a*/, void* /*b*/) {
    __asm {
        push ebp
        mov ebp, esp
        push ebx
        push esi
        push edi
        mov ebx, 0x0B0B0B0B
        mov edi, 0x0D0D0D0D
        mov esi, esp
        push dword ptr [ebp + 20]
        push dword ptr [ebp + 16]
        mov ecx, [ebp + 12]
        call dword ptr [ebp + 8]
        sub esi, esp
        mov g_esp_delta, esi
        mov dword ptr [g_saved], ebx
        mov dword ptr [g_saved + 4], edi
        lea esp, [ebp - 12]
        pop edi
        pop esi
        pop ebx
        pop ebp
        ret
    }
}
// thiscall(ecx = self), no stack argument, plain ret
__declspec(naked) static uint32_t __cdecl call_this0(uint32_t /*fn*/, void* /*self*/) {
    __asm {
        push ebp
        mov ebp, esp
        push ebx
        push esi
        push edi
        mov ebx, 0x0B0B0B0B
        mov edi, 0x0D0D0D0D
        mov esi, esp
        mov ecx, [ebp + 12]
        call dword ptr [ebp + 8]
        sub esi, esp
        mov g_esp_delta, esi
        mov dword ptr [g_saved], ebx
        mov dword ptr [g_saved + 4], edi
        lea esp, [ebp - 12]
        pop edi
        pop esi
        pop ebx
        pop ebp
        ret
    }
}

// ---- a mission object as far as the hooks read it ---------------------------------------------------------------------
struct FakeMission {
    unsigned char bytes[0x1000];
    unsigned char objective[2][0x80];
    void* vector[2];
    unsigned char team[0x100];
};
static void put_float(unsigned char* p, float v) { memcpy(p, &v, 4); }
static float get_float(const unsigned char* p) { float v; memcpy(&v, p, 4); return v; }
static uint32_t get32(const unsigned char* p) { uint32_t v; memcpy(&v, p, 4); return v; }

// kinds[i] = kind of objective i (0 = no such objective)
static void make_mission(FakeMission* f, uint32_t definition, unsigned char kind0, unsigned char kind1) {
    memset(f, 0, sizeof(*f));
    put32at(f->bytes + 520, definition);
    put32at(f->bytes + 624, 56);  // run-time id
    put32at(f->bytes + 612, 4);   // running
    int n = 0;
    const unsigned char kinds[2] = {kind0, kind1};
    for (int i = 0; i < 2; i++) {
        if (!kinds[i]) continue;
        f->objective[n][12] = (unsigned char)n;
        f->objective[n][13] = kinds[i];
        f->vector[n] = f->objective[n];
        n++;
    }
    put32at(f->bytes + 528, (uint32_t)(uintptr_t)&f->vector[0]);
    put32at(f->bytes + 532, (uint32_t)(uintptr_t)&f->vector[n]);
    f->team[12] = 3;  // playing
    put32at(f->bytes + 0x18C + 4 * 1, (uint32_t)(uintptr_t)f->team);
    InitializeCriticalSection((CRITICAL_SECTION*)(f->bytes + 712));
}
static void drop_mission(FakeMission* f) { DeleteCriticalSection((CRITICAL_SECTION*)(f->bytes + 712)); }
static bool lock_free(FakeMission* f) {
    CRITICAL_SECTION* cs = (CRITICAL_SECTION*)(f->bytes + 712);
    return cs->OwningThread == nullptr && cs->RecursionCount == 0;
}

// ---- fakes of the server functions the failure path calls --------------------------------------------------------------
static volatile uint32_t g_team_answer = 1, g_team_asked = 0, g_team_calls = 0;
// stands for 0x66E0E0: thiscall(ecx = mission, character id) retn 4
static uint32_t __fastcall fake_team_of(void* /*mission*/, void*, uint32_t character) {
    g_team_asked = character;
    g_team_calls++;
    return g_team_answer;
}
static volatile uint32_t g_copy_calls = 0, g_copy_source = 0;
// stands for 0x41B9F0: thiscall(ecx = slot, const CString*) retn 4
static void* __fastcall fake_string_copy(uint32_t* slot, void*, const void* source) {
    g_copy_calls++;
    g_copy_source = (uint32_t)(uintptr_t)source;
    *slot = 0x5EED5EED;
    return slot;
}
static volatile uint32_t g_fail_calls = 0, g_fail_flag = 0xFF, g_fail_value = 0xFF, g_fail_text = 0;
static void* volatile g_fail_mission = nullptr;
static void* volatile g_fail_conn = nullptr;
static volatile bool g_fail_locked = false;
static volatile uint32_t g_fail_new_state = 5;
// stands for 0x66C630: thiscall(ecx = mission, connection, u8, u32, CString by value) retn 10h
static void __fastcall fake_fail(void* mission, void*, void* conn, uint32_t flag, uint32_t value, uint32_t text) {
    g_fail_calls++;
    g_fail_mission = mission;
    g_fail_conn = conn;
    g_fail_flag = flag & 0xFF;
    g_fail_value = value;
    g_fail_text = text;
    CRITICAL_SECTION* cs = (CRITICAL_SECTION*)((unsigned char*)mission + 712);
    g_fail_locked = cs->OwningThread == (HANDLE)(uintptr_t)GetCurrentThreadId() && cs->RecursionCount == 1;
    put32at((unsigned char*)mission + 612, g_fail_new_state);
}

struct TimeoutPacket { void* vtbl; LONG refs; uint32_t pad[3]; uint32_t mission; };

static void test_mc_timeout() {
    CHECK(*(unsigned char*)0x677230 == 0xE9 && in_dll(call_target(0x677230)));
    CHECK(*(unsigned char*)0x677236 == 0x56);  // push esi: where the trampoline resumes
    // the 580 body: mov eax,777h / mov esp,ebp / pop ebp / ret 8
    static const unsigned char body[] = {0xB8, 0x77, 0x07, 0x00, 0x00, 0x8B, 0xE5, 0x5D, 0xC2, 0x08, 0x00};
    cm::Saved s_body, s_team, s_copy, s_fail;
    cm::stub(&s_body, 0x677236, body, sizeof(body));
    cm::jump_stub(&s_team, 0x66E0E0, (void*)fake_team_of);
    cm::jump_stub(&s_copy, 0x41B9F0, (void*)fake_string_copy);
    cm::jump_stub(&s_fail, 0x66C630, (void*)fake_fail);
    const uint32_t empty_before = *(uint32_t*)0x9622FC;
    *(uint32_t*)0x9622FC = 0x00ABCDEF;  // "constructed" (the fake copy does not read it)

    unsigned char* conn = (unsigned char*)calloc(1, 0x1200);
    put32at(conn, 0x8EA9A4);
    put32at(conn + 0xAA4, 12579);
    TimeoutPacket p = {nullptr, 5, {}, 56};
    FakeMission* f = (FakeMission*)malloc(sizeof(FakeMission));

    // 1. a mission without a kind 30 objective: the 580 handler, nothing else
    make_mission(f, 6000, 1, 0);
    g_fail_calls = g_team_calls = g_copy_calls = 0;
    g_esp_delta = 0x7FFFFFFF;
    CHECK(call_this2(0x677230, f->bytes, conn, &p) == 0x777);
    CHECK(g_esp_delta == 0 && g_saved[0] == 0x0B0B0B0B && g_saved[1] == 0x0D0D0D0D);
    CHECK(g_fail_calls == 0 && g_team_calls == 0 && p.refs == 5 && f->bytes[652] == 0 && lock_free(f));
    drop_mission(f);

    // 2. an eat item mission, running, the sender's team playing: failed once, as 0x6758E1 does it
    make_mission(f, 6200, 30, 0);
    g_fail_calls = g_team_calls = g_copy_calls = 0;
    g_team_answer = 1; g_fail_new_state = 5; g_fail_locked = false;
    g_esp_delta = 0x7FFFFFFF;
    CHECK(call_this2(0x677230, f->bytes, conn, &p) == 0);  // the 580 body is not run
    CHECK(g_esp_delta == 0 && g_saved[0] == 0x0B0B0B0B && g_saved[1] == 0x0D0D0D0D);
    CHECK(g_team_calls == 1 && g_team_asked == 12579);
    CHECK(g_copy_calls == 1 && g_copy_source == 0x9622FC);
    CHECK(g_fail_calls == 1 && g_fail_mission == (void*)f->bytes && g_fail_conn == (void*)conn);
    CHECK(g_fail_flag == 0 && g_fail_value == 0 && g_fail_text == 0x5EED5EED);
    CHECK(g_fail_locked && lock_free(f));       // under the mission lock, released afterwards
    CHECK(p.refs == 4 && f->bytes[652] == 1);   // request released once; "time ran out" as the 580 handler sets it

    // 3. the same mission again (now state 5 by the fake): a second McTimeout changes nothing
    g_fail_calls = g_team_calls = 0;
    CHECK(call_this2(0x677230, f->bytes, conn, &p) == 0 && g_esp_delta == 0);
    CHECK(g_fail_calls == 0 && g_team_calls == 0 && p.refs == 3 && lock_free(f));
    drop_mission(f);

    // 4. the eat objective second in the list, other teams still playing (state stays 4)
    make_mission(f, 6201, 1, 30);
    g_fail_calls = 0; g_fail_new_state = 4;
    CHECK(call_this2(0x677230, f->bytes, conn, &p) == 0 && g_fail_calls == 1 && p.refs == 2 && lock_free(f));
    // the sender's team has failed meanwhile: the server's lookup answers 0
    g_fail_calls = 0; g_team_answer = 0;
    CHECK(call_this2(0x677230, f->bytes, conn, &p) == 0 && g_fail_calls == 0 && p.refs == 1 && lock_free(f));
    g_team_answer = 17;  // not a team number
    p.refs = 5;
    CHECK(call_this2(0x677230, f->bytes, conn, &p) == 0 && g_fail_calls == 0 && p.refs == 4);
    g_team_answer = 2;   // a team slot that is empty
    CHECK(call_this2(0x677230, f->bytes, conn, &p) == 0 && g_fail_calls == 0 && p.refs == 3);
    g_team_answer = 1;
    drop_mission(f);

    // 5. success first: the team achieved every objective (+30h), or already succeeded (state 4) -> no failure
    make_mission(f, 6200, 30, 0);
    f->team[0x30] = 1;
    g_fail_calls = 0;
    p.refs = 5;
    CHECK(call_this2(0x677230, f->bytes, conn, &p) == 0 && g_fail_calls == 0 && p.refs == 4 && lock_free(f));
    f->team[0x30] = 0; f->team[12] = 4;
    CHECK(call_this2(0x677230, f->bytes, conn, &p) == 0 && g_fail_calls == 0 && p.refs == 3);
    f->team[12] = 5;
    CHECK(call_this2(0x677230, f->bytes, conn, &p) == 0 && g_fail_calls == 0 && p.refs == 2);
    // not running yet (state 3): nothing, and the flag is not set
    f->team[12] = 3; f->bytes[652] = 0;
    put32at(f->bytes + 612, 3);
    g_team_calls = 0;
    CHECK(call_this2(0x677230, f->bytes, conn, &p) == 0 && g_fail_calls == 0 && g_team_calls == 0 && f->bytes[652] == 0);
    CHECK(p.refs == 1);
    // a null request reaches no release
    put32at(f->bytes + 612, 4);
    g_fail_new_state = 5;
    CHECK(call_this2(0x677230, f->bytes, conn, nullptr) == 0 && g_fail_calls == 1 && g_esp_delta == 0 && lock_free(f));
    // the server's empty string not constructed: no call into 0x66C630
    put32at(f->bytes + 612, 4);
    *(uint32_t*)0x9622FC = 0;
    g_fail_calls = 0; g_copy_calls = 0;
    p.refs = 5;
    CHECK(call_this2(0x677230, f->bytes, conn, &p) == 0 && g_fail_calls == 0 && g_copy_calls == 0 && p.refs == 4);
    drop_mission(f);

    *(uint32_t*)0x9622FC = empty_before;
    cm::restore(&s_fail);
    cm::restore(&s_copy);
    cm::restore(&s_team);
    cm::restore(&s_body);
    free(f);
    free(conn);
}

static void test_accept_time() {
    CHECK(*(unsigned char*)0x66CA70 == 0xE9 && in_dll(call_target(0x66CA70)));
    static const unsigned char keep_this[6] = {0x89, 0x8D, 0x48, 0xFF, 0xFF, 0xFF};  // mov [ebp-0B8h],ecx
    CHECK(memcmp((void*)0x66CA79, keep_this, 6) == 0);
    // the 580 body: mov eax,[ecx+290h] / mov esp,ebp / pop ebp / ret
    static const unsigned char body[] = {0x8B, 0x81, 0x90, 0x02, 0x00, 0x00, 0x8B, 0xE5, 0x5D, 0xC3};
    cm::Saved saved;
    cm::stub(&saved, 0x66CA79, body, sizeof(body));
    FakeMission* f = (FakeMission*)malloc(sizeof(FakeMission));
    float seen;
    uint32_t bits;

    // eat item mission 6200, the client sent distance 0: the route of 6200 (built in; no MissionEatItem.txt here)
    make_mission(f, 6200, 30, 0);
    g_esp_delta = 0x7FFFFFFF;
    bits = call_this0(0x66CA70, f->bytes);
    memcpy(&seen, &bits, 4);
    CHECK(g_esp_delta == 0 && g_saved[0] == 0x0B0B0B0B && g_saved[1] == 0x0D0D0D0D);
    CHECK(seen > 2100.0f && seen < 2115.0f && get_float(f->bytes + 656) == seen);
    const float route6200 = seen;
    // a second call keeps the value (it is not 0 any more)
    bits = call_this0(0x66CA70, f->bytes);
    memcpy(&seen, &bits, 4);
    CHECK(seen == route6200 && g_esp_delta == 0);
    // the client's own distance is kept
    put_float(f->bytes + 656, 123.5f);
    bits = call_this0(0x66CA70, f->bytes);
    memcpy(&seen, &bits, 4);
    CHECK(seen == 123.5f && get_float(f->bytes + 656) == 123.5f);
    drop_mission(f);

    // 6201 has its own route; a mission without a definition of its own uses the default (= the route of 6200)
    make_mission(f, 6201, 30, 0);
    bits = call_this0(0x66CA70, f->bytes);
    memcpy(&seen, &bits, 4);
    CHECK(seen > 2000.0f && seen < 2010.0f);
    drop_mission(f);
    make_mission(f, 9999, 1, 30);  // the eat objective has index 1: default definition
    bits = call_this0(0x66CA70, f->bytes);
    memcpy(&seen, &bits, 4);
    CHECK(seen == route6200);
    drop_mission(f);

    // no kind 30 objective: +656 stays 0 (the 580 rule), also with an empty objective list
    make_mission(f, 6000, 1, 0);
    CHECK(call_this0(0x66CA70, f->bytes) == 0 && get32(f->bytes + 656) == 0 && g_esp_delta == 0);
    drop_mission(f);
    make_mission(f, 6200, 0, 0);
    CHECK(call_this0(0x66CA70, f->bytes) == 0 && get32(f->bytes + 656) == 0);
    drop_mission(f);

    cm::restore(&saved);
    free(f);
    // the neighbours of the two new detours are still in place
    CHECK(*(unsigned char*)0x675790 == 0xE9 && *(unsigned char*)0x668C40 == 0xE9 && *(unsigned char*)0x68BA80 == 0xE9);
}

static void test_round11b() {
    test_mc_timeout();
    test_accept_time();
}

}  // namespace r11b

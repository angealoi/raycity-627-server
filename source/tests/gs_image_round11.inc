// Part of gs_image_test.cpp (included there): round 11, area "pcbang", on the mapped GameServer image with the patches
// of the DLL applied (specs-20261125\native-round11-fixes.md).
//   P1 login      the real code from 0x555A3A (flag cleared) is run with the frame of the handler 0x555940: the DLL's
//                 stub, then either the server's own PC room path (text copy 0x462EB0 replaced by a counter, flag set)
//                 or straight to 0x555A9B. The list of rc627.ini is written and removed by the test (the DLL reads it
//                 at every login). The client's PC room text decides nothing any more.
//   P2 tick loop  0x656A1A is entered with an entry of the list: 601 never gets here (earlier test), 602 and 605 go
//                 to "next entry", everything else to the database write.
//   P3 entry      0x656D0E..0x656E42 is run with the frame of 0x656930: the stub picks the skill, the server's own
//                 lookup 0x706380 / 0x661A80 finds the row in a map built here, the entry the server builds is
//                 taken at the push_back call.
//   P4 entry call the replaced call at 0x55D5C9 is called like the event handler calls it: PcUserInPcBang through the
//                 EXE's operator new, queue and destructor, then the server's 0x656930 with both arguments.
//   P5 / P6       the three fragments of 0x6703C0 that write MrSuccess +45h are run in order for the charm
//                 combinations.
// Uses cm:: (gs_image_car_mission.inc).

namespace r11 {

static volatile int g_esp_delta = 0x7FFFFFFF;
static volatile uint32_t g_regs[3];

// ---- P1 ------------------------------------------------------------------------------------------------------------------
static int g_type_copies = 0;
static const char* g_type_text = nullptr;
static void* g_type_dest = nullptr;
// stands for 0x462EB0: thiscall(ecx = session + 0A9Ch, const char* text) retn 4
static void __fastcall fake_type_copy(void* dest, void*, const char* text) {
    g_type_copies++;
    g_type_dest = dest;
    g_type_text = text;
}

// Frame of 0x555940 ([ebp-8] = packet, [ebp-200h] = session), then the server code from 0x555A34
// (mov eax,[ebp-200h] / mov byte [eax+940h],0). The `ret` planted at 0x555A9B comes back here.
__declspec(naked) static void __cdecl run_login_fragment(void* /*session*/, void* /*packet*/) {
    __asm {
        push ebp
        mov ebp, esp
        sub esp, 0x204
        push ebx
        push esi
        push edi
        mov eax, [ebp + 8]
        mov [ebp - 0x200], eax
        mov eax, [ebp + 12]
        mov [ebp - 8], eax
        mov ebx, 0x0B0B0B0B
        mov edi, 0x0D0D0D0D
        mov esi, esp
        mov ecx, 0x555A34
        call ecx
        sub esi, esp
        mov g_esp_delta, esi
        mov dword ptr [g_regs], ebx
        mov dword ptr [g_regs + 4], edi
        pop edi
        pop esi
        pop ebx
        mov esp, ebp
        pop ebp
        ret
    }
}

struct LoginPacket { unsigned char head[20]; const char* id; uint32_t usn; const char* pc_type; const char* pc_id; };
static_assert(offsetof(LoginPacket, id) == 0x14 && offsetof(LoginPacket, pc_type) == 0x1C, "PqUserLogin +14h / +1Ch");

static int login_flag(const char* id, const char* client_pc_text) {
    static unsigned char session[0x1200];
    memset(session, 0, sizeof(session));
    session[0x940] = 0x77;  // the fragment starts by clearing it
    LoginPacket packet = {};
    packet.id = id;
    packet.pc_type = client_pc_text;
    packet.pc_id = "_";
    g_type_copies = 0;
    g_esp_delta = 0x7FFFFFFF;
    run_login_fragment(session, &packet);
    CHECK(g_esp_delta == 0 && g_regs[0] == 0x0B0B0B0B && g_regs[1] == 0x0D0D0D0D);
    const int flag = session[0x940];
    // the server's own PC room path ran exactly when the flag is set: text of the request copied to session + 0A9Ch
    CHECK(g_type_copies == (flag ? 1 : 0));
    if (flag) CHECK(g_type_dest == session + 0xA9C && g_type_text == client_pc_text);
    return flag;
}

static void test_login() {
    CHECK(*(unsigned char*)0x555A41 == 0xE9 && in_dll(call_target(0x555A41)));
    for (uint32_t a = 0x555A46; a < 0x555A5E; a++) CHECK(*(unsigned char*)(uintptr_t)a == 0x90);
    CHECK(*(unsigned char*)0x555A3A == 0xC6 && *(unsigned char*)0x555A5E == 0x8B);  // neighbours untouched
    cm::Saved s_copy, s_end;
    cm::jump_stub(&s_copy, 0x462EB0, (void*)fake_type_copy);
    cm::stub(&s_end, 0x555A9B, cm::kRet, sizeof(cm::kRet));

    wchar_t ini[MAX_PATH];
    GetModuleFileNameW(nullptr, ini, MAX_PATH);
    wchar_t* slash = wcsrchr(ini, L'\\');
    wcscpy(slash ? slash + 1 : ini, L"rc627.ini");
    const bool existed = GetFileAttributesW(ini) != INVALID_FILE_ATTRIBUTES;
    CHECK(!existed);  // the build output folder has no rc627.ini: every switch is at its default
    if (!existed) {
        // no list: nobody is a PC room, whatever the client sends ("0" is what the test command line sends)
        CHECK(login_flag("testuser", "0") == 0 && login_flag("testuser", "_") == 0 && login_flag("testuser", "PCBANG01") == 0);
        // listed logins, and only they
        CHECK(WritePrivateProfileStringW(L"pcbang", L"logins", L"someone, TestUser ,x", ini));
        CHECK(login_flag("testuser", "_") == 1);   // 580: "_" = not a PC room
        CHECK(login_flag("testuser", "0") == 1 && login_flag("TESTUSER", "0") == 1 && login_flag("x", "_") == 1);
        CHECK(login_flag("testuserkr", "0") == 0 && login_flag("test", "0") == 0 && login_flag("", "0") == 0);
        // the list is read at every login
        CHECK(WritePrivateProfileStringW(L"pcbang", L"logins", L"testuserkr", ini));
        CHECK(login_flag("testuser", "0") == 0 && login_flag("testuserkr", "_") == 1);
        CHECK(WritePrivateProfileStringW(L"pcbang", L"logins", L"", ini));
        CHECK(login_flag("testuserkr", "0") == 0);
        WritePrivateProfileStringW(nullptr, nullptr, nullptr, ini);  // flush the profile cache
        DeleteFileW(ini);
        CHECK(GetFileAttributesW(ini) == INVALID_FILE_ATTRIBUTES);
        CHECK(login_flag("testuser", "0") == 0);
    }
    cm::restore(&s_copy);
    cm::restore(&s_end);
}

// ---- P2 ------------------------------------------------------------------------------------------------------------------
// Frame of 0x656930 with [ebp-28h] = entry, entered at 0x656A1A (mov ecx,[ebp-28h] / movzx edx,word [ecx+4]).
__declspec(naked) static uint32_t __cdecl run_tick_test(const void* /*entry*/) {
    __asm {
        push ebp
        mov ebp, esp
        sub esp, 0x344
        push esi
        mov eax, [ebp + 8]
        mov [ebp - 0x28], eax
        mov esi, esp
        mov ecx, 0x656A1A
        call ecx
        sub esi, esp
        mov g_esp_delta, esi
        pop esi
        mov esp, ebp
        pop ebp
        ret
    }
}

static void test_tick_loop() {
    CHECK(*(unsigned char*)0x656A21 == 0xE9 && in_dll(call_target(0x656A21)));
    for (uint32_t a = 0x656A26; a < 0x656A2E; a++) CHECK(*(unsigned char*)(uintptr_t)a == 0x90);
    CHECK(*(unsigned char*)0x656A1A == 0x8B && *(unsigned char*)0x656A2E == 0x8B);
    cm::Saved s_next, s_write;
    static const unsigned char next_code[6] = {0xB8, 0x01, 0x00, 0x00, 0x00, 0xC3};   // "next entry"
    static const unsigned char write_code[6] = {0xB8, 0x02, 0x00, 0x00, 0x00, 0xC3};  // "database write"
    cm::stub(&s_next, 0x65699C, next_code, sizeof(next_code));
    cm::stub(&s_write, 0x656A2E, write_code, sizeof(write_code));
    struct Entry { int32_t idx; uint16_t skill; uint16_t pad; uint32_t rest[10]; } entry = {};
    static_assert(sizeof(Entry) == 0x30, "entry of the list at session + 0EBCh");
    static_assert(offsetof(Entry, rest) + 7 * 4 == 0x24, "start tick of an entry");
    // round 14: the NW entries (IDX 0, start tick 0, effect 1005 / 1002 / 1004) are skipped as well; a stored
    // entry of the same effects (its row's IDX, or the tick it was loaded at) is written as before
    for (int kind = 0; kind < 4; kind++) {
        entry.idx = (kind == 1) ? 13 : (kind == 3) ? -1 : 0;
        entry.rest[7] = (kind == 2) ? 0x00012345 : 0;
        for (uint32_t skill = 0; skill <= 0xFFFF; skill++) {
            entry.skill = (uint16_t)skill;
            g_esp_delta = 0x7FFFFFFF;
            const uint32_t where = run_tick_test(&entry);
            const bool nw = kind == 0 && (skill == 1005 || skill == 1002 || skill == 1004);
            const uint32_t expected = (skill == 602 || skill == 605 || nw) ? 1u : 2u;
            if (where != expected || g_esp_delta != 0) { CHECK(where == expected); CHECK(g_esp_delta == 0); break; }
        }
        g_checks++;
    }
    cm::restore(&s_next);
    cm::restore(&s_write);
}

// ---- P3 ------------------------------------------------------------------------------------------------------------------
struct UsingEntry {
    int32_t idx; uint16_t skill; uint16_t pad; uint32_t a, b, c; float p0, p1, p2, p3; uint32_t start, wait, affect;
};
static_assert(sizeof(UsingEntry) == 0x30 && offsetof(UsingEntry, start) == 0x24, "entry of the list at session + 0EBCh");
static UsingEntry g_pushed;
static int g_pushes = 0;
static void* g_push_list = nullptr;
// stands for 0x5EB020: thiscall(ecx = list, const entry*) retn 4
static void __fastcall fake_push_back(void* list, void*, const UsingEntry* entry) {
    g_pushes++;
    g_push_list = list;
    g_pushed = *entry;
}

// Frame of 0x656930 ([ebp-314h] = session, [ebp-0Ch] = iCafe grade), entered at 0x656D0E. The two slots the server
// leaves unwritten are filled with a pattern first. The `ret` planted at 0x656E47 comes back here.
__declspec(naked) static void __cdecl run_pick(void* /*session*/, uint32_t /*grade*/) {
    __asm {
        push ebp
        mov ebp, esp
        sub esp, 0x344
        push ebx
        push esi
        push edi
        mov eax, [ebp + 8]
        mov [ebp - 0x314], eax
        mov eax, [ebp + 12]
        mov [ebp - 0x0C], al
        mov dword ptr [ebp - 0x48], 0xAAAA5555
        mov dword ptr [ebp - 0x44], 0x5555AAAA
        mov ebx, 0x0B0B0B0B
        mov edi, 0x0D0D0D0D
        mov esi, esp
        mov ecx, 0x656D0E
        call ecx
        sub esi, esp
        mov g_esp_delta, esi
        mov dword ptr [g_regs], ebx
        mov dword ptr [g_regs + 4], edi
        pop edi
        pop esi
        pop ebx
        mov esp, ebp
        pop ebp
        ret
    }
}

static int pick(uint32_t grade, bool pcbang) {
    static unsigned char session[0x1200];
    memset(session, 0, sizeof(session));
    session[0x940] = pcbang ? 1 : 0;
    g_pushes = 0;
    memset(&g_pushed, 0xEE, sizeof(g_pushed));
    g_esp_delta = 0x7FFFFFFF;
    run_pick(session, grade);
    CHECK(g_esp_delta == 0 && g_regs[0] == 0x0B0B0B0B && g_regs[1] == 0x0D0D0D0D);
    CHECK(g_pushes <= 1 && (g_pushes == 0 || g_push_list == session + 0xEBC));
    return g_pushes ? g_pushed.skill : 0;
}

// node of the STLport map at 0x964730 + 3Ch as 0x661A80 walks it: +8 left, +0Ch right, +10h key, +14h value
struct DefNode { uint32_t color; void* parent; DefNode* left; DefNode* right; uint16_t key; uint16_t pad; uint32_t* begin; uint32_t* end; uint32_t* cap; };
static_assert(offsetof(DefNode, key) == 0x10 && offsetof(DefNode, begin) == 0x14, "skill definition map node");

static void test_pick() {
    CHECK(*(unsigned char*)0x656D14 == 0xE9 && in_dll(call_target(0x656D14)));
    for (uint32_t a = 0x656D19; a < 0x656D34; a++) CHECK(*(unsigned char*)(uintptr_t)a == 0x90);
    CHECK(*(unsigned char*)0x656D0E == 0x66 && *(unsigned char*)0x656D34 == 0x0F);
    cm::Saved s_push, s_end;
    cm::jump_stub(&s_push, 0x5EB020, (void*)fake_push_back);
    cm::stub(&s_end, 0x656E47, cm::kRet, sizeof(cm::kRet));

    // definitions: 601 (left), 602 (root), 605 (right); row 0 of each = 38h bytes, +0 / +4 / +8 ints, +0Ch.. floats
    static uint32_t rows[3][14];
    static DefNode nodes[3];
    void** map = (void**)(0x964730 + 0x3C);
    void* saved_map[4];
    memcpy(saved_map, map, sizeof(saved_map));
    static const uint16_t keys[3] = {601, 602, 605};
    for (int i = 0; i < 3; i++) {
        memset(rows[i], 0, sizeof(rows[i]));
        rows[i][0] = 150 + i; rows[i][1] = 250 + i; rows[i][2] = 10 + i;
        const float f[4] = {1.5f + i, 2.5f, 3.5f, 4.5f};
        memcpy(&rows[i][3], f, sizeof(f));
        nodes[i].key = keys[i];
        nodes[i].left = nodes[i].right = nullptr;
        nodes[i].begin = rows[i];
        nodes[i].end = rows[i] + 14;
    }
    nodes[1].left = &nodes[0];
    nodes[1].right = &nodes[2];
    map[1] = &nodes[1];  // header: +4 = root

    // 580 behaviour kept: no grade and no PC room -> nothing; iCafe -> 601 / 602 with the two slots left as they were
    CHECK(pick(0, false) == 0 && pick(3, false) == 0);
    CHECK(pick(1, false) == 601 && g_pushed.idx == -1 && g_pushed.a == 150 && g_pushed.start == 0);
    CHECK(g_pushed.wait == 0xAAAA5555 && g_pushed.affect == 0x5555AAAA);
    CHECK(pick(2, false) == 602 && g_pushed.a == 151 && g_pushed.wait == 0xAAAA5555);
    CHECK(pick(1, true) == 601 && pick(2, true) == 602);  // an iCafe grade comes first
    // PC room: the entry of 605, built by the server from row 0 of its definition
    CHECK(pick(0, true) == 605);
    CHECK(g_pushed.idx == -1 && g_pushed.a == 152 && g_pushed.b == 252 && g_pushed.c == 12);
    CHECK(g_pushed.p0 == 3.5f && g_pushed.p1 == 2.5f && g_pushed.p2 == 3.5f && g_pushed.p3 == 4.5f);
    CHECK(g_pushed.start == 0 && g_pushed.wait == 0 && g_pushed.affect == 0);
    CHECK(pick(3, true) == 605);
    // 605 without a definition row (empty vector, then no node): no entry, and the server's int 3 is not reached
    nodes[2].end = nodes[2].begin;
    CHECK(pick(0, true) == 0);
    nodes[2].end = rows[2] + 14;
    nodes[1].right = nullptr;
    CHECK(pick(0, true) == 0);
    CHECK(pick(1, true) == 601);
    nodes[1].right = &nodes[2];
    CHECK(pick(0, true) == 605);

    memcpy(map, saved_map, sizeof(saved_map));
    CHECK(pick(0, true) == 0);  // the unconstructed map of this process: nothing found
    cm::restore(&s_push);
    cm::restore(&s_end);
}

// ---- P4 ------------------------------------------------------------------------------------------------------------------
static int g_refreshes = 0;
static void* g_refresh_conn = nullptr;
static uint32_t g_refresh_args[2];
static int g_allocs_at_refresh = 0;
// stands for 0x656930: thiscall(ecx = session, skill, logout) retn 8
static int __fastcall fake_refresh(void* conn, void*, uint32_t skill, uint32_t logout) {
    g_refreshes++;
    g_refresh_conn = conn;
    g_refresh_args[0] = skill;
    g_refresh_args[1] = logout;
    g_allocs_at_refresh = g_allocs;
    return 0x1234;
}
// stands in vftable slot 0 of PcUserInPcBang (deleting destructor 0x434920, thiscall(flags) retn 4): takes a copy of
// the object as the server destroys it, then runs the real destructor
static unsigned char g_state_copy[0x1C];
static int g_state_dtors = 0;
static void* __fastcall spy_state_dtor(void* self, void*, uint32_t flags) {
    g_state_dtors++;
    memcpy(g_state_copy, self, sizeof(g_state_copy));
    return ((void*(__fastcall*)(void*, void*, uint32_t))0x434920)(self, nullptr, flags);
}
// thiscall(ecx = self, a, b) retn 8 through a frame that measures esp
__declspec(naked) static uint32_t __cdecl call_this2(void* /*fn*/, void* /*self*/, uint32_t /*a*/, uint32_t /*b*/) {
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
        mov dword ptr [g_regs], ebx
        mov dword ptr [g_regs + 4], edi
        lea esp, [ebp - 12]
        pop edi
        pop esi
        pop ebx
        pop ebp
        ret
    }
}

// test_enter (round 11: the packet built by the DLL) moved to gs_image_round14.inc: r14::test_enter_nw.

// ---- P5 / P6 -------------------------------------------------------------------------------------------------------------
// Frame of 0x6703C0 with [ebp-9Ch] = packet and [ebp-7B0h] = popping factor; runs the server code at `entry` until
// the `ret` planted behind the fragment.
__declspec(naked) static void __cdecl run_success_fragment(uint32_t /*entry*/, void* /*packet*/, float /*factor*/) {
    __asm {
        push ebp
        mov ebp, esp
        sub esp, 0x7D4
        push esi
        mov eax, [ebp + 12]
        mov [ebp - 0x9C], eax
        mov eax, [ebp + 16]
        mov [ebp - 0x7B0], eax
        mov esi, esp
        call dword ptr [ebp + 8]
        sub esi, esp
        mov g_esp_delta, esi
        pop esi
        mov esp, ebp
        pop ebp
        ret
    }
}

// The byte MrSuccess +45h after the three writes of 0x6703C0, for a popping factor and the two shares.
static int notice(float factor, int32_t exp_share, int32_t car_share) {
    unsigned char packet[0x80];
    memset(packet, 0xEE, sizeof(packet));
    run_success_fragment(0x670596, packet, factor);  // start value
    CHECK(g_esp_delta == 0);
    run_success_fragment(0x67090E, packet, factor);  // popping charm in use?
    CHECK(g_esp_delta == 0);
    memcpy(packet + 0x30, &exp_share, 4);            // 0x670978 / 0x670985 and the sums behind them
    memcpy(packet + 0x34, &car_share, 4);
    run_success_fragment(0x670D44, packet, factor);  // shares paid?
    CHECK(g_esp_delta == 0);
    return packet[0x45];
}

static void test_popping_notice() {
    CHECK(*(unsigned char*)0x67059F == 0x00 && *(unsigned char*)0x670932 == 0x01);
    static const unsigned char start[4] = {0xC6, 0x40, 0x45, 0x00}, charm[4] = {0xC6, 0x42, 0x45, 0x01};
    static const unsigned char clear1[4] = {0xC6, 0x40, 0x45, 0x00}, clear2[4] = {0xC6, 0x42, 0x45, 0x00};
    CHECK(memcmp((void*)0x67059C, start, 4) == 0 && memcmp((void*)0x67092F, charm, 4) == 0);
    CHECK(memcmp((void*)0x670D56, clear1, 4) == 0 && memcmp((void*)0x670D6C, clear2, 4) == 0);  // unchanged
    cm::Saved s1, s2, s3;
    cm::stub(&s1, 0x6705A0, cm::kRet, 1);
    cm::stub(&s2, 0x670933, cm::kRet, 1);
    cm::stub(&s3, 0x670D70, cm::kRet, 1);
    // none / experience charm only / popping charm only / both (a popping charm of 200 % is the factor 1.0)
    CHECK(notice(0.0f, 0, 0) == 0);    // 580: 1, the line everybody saw
    CHECK(notice(0.0f, 30, 0) == 0);
    CHECK(notice(1.0f, 0, 0) == 1);    // the popping charm alone has no effect: the line
    CHECK(notice(1.0f, 130, 0) == 0);
    // car experience charm, and the PC room case (the popping charm's own part is in the shares)
    CHECK(notice(0.0f, 0, 6) == 0 && notice(1.0f, 0, 6) == 0 && notice(1.0f, 100, 100) == 0);
    CHECK(notice(0.5f, 0, 0) == 1 && notice(-1.0f, 0, 0) == 1);
    cm::restore(&s1);
    cm::restore(&s2);
    cm::restore(&s3);
}

static void test_round11() {
    test_login();
    test_tick_loop();
    test_pick();
    // P4: r14::test_enter_nw (gs_image_round14.inc)
    test_popping_notice();
}

}  // namespace r11

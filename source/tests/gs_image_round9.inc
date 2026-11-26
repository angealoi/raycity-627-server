// Part of gs_image_test.cpp (included there): the round 9 fixes on the mapped GameServer image with the patches of
// the DLL applied (specs-20261125\native-round9-fixes.md).
//   kind 30     the dispatch of 0x6684A0 (objectives of a mission definition) is EXECUTED from 0x6684B0 with a frame
//               like the function's own: the DLL's stub, then the server's bound check, index table and jump table.
//               The first instruction of every case body is replaced for the test by `mov eax,<its address> / ret`.
//   has quest   the real 0x6DEAD0 runs on a dealer object with a quest id list; the lookup 0x6A03B0 and the test
//               0x6AB5F0 are replaced by fakes with the callee conventions of the originals. An id without a
//               definition (the server's `int 3`) is skipped.
//   quest list  the stub at 0x6E4DC4 is entered like the handler 0x6E4C80 enters the replaced instructions (eax =
//               definition, frame slots [ebp-28h] / [ebp-2Ch]); the "next" anchor and the resume address are
//               replaced by returns that tell which one was reached.
// Uses cm:: (gs_image_car_mission.inc).

namespace r9 {

static volatile int g_esp_delta = 0x7FFFFFFF;

// ---- kind 30 in 0x6684A0 ---------------------------------------------------------------------------------------------
// The server code reads the record from [ebp+0Ch]: it is this function's second argument.
__declspec(naked) static uint32_t __cdecl mission_obj_dispatch(void* /*out*/, const void* /*record*/) {
    __asm {
        push ebp
        mov ebp, esp
        sub esp, 0x800
        mov ecx, 0x6684B0
        call ecx
        mov esp, ebp
        pop ebp
        ret
    }
}

static void test_mission_objective_kind30() {
    CHECK(*(unsigned char*)0x6684B3 == 0xE8 && in_dll(call_target(0x6684B3)));
    static const unsigned char nops[4] = {0x90, 0x90, 0x90, 0x90};
    CHECK(memcmp((void*)0x6684B8, nops, 4) == 0);
    static const unsigned char before[3] = {0x8B, 0x45, 0x0C};                    // mov eax,[ebp+0Ch]
    static const unsigned char after[6] = {0x8B, 0x95, 0x54, 0xFE, 0xFF, 0xFF};   // mov edx,[ebp-1ACh]
    CHECK(memcmp((void*)0x6684B0, before, 3) == 0 && memcmp((void*)0x6684BC, after, 6) == 0);
    CHECK(*(unsigned char*)0x68BA80 == 0xE9 && in_dll(call_target(0x68BA80)));    // the other half of the pair

    uint32_t jump[17];
    memcpy(jump, (void*)0x668BCC, sizeof(jump));
    CHECK(jump[0] == 0x6684EC && jump[8] == 0x6688A0 && jump[16] == 0x668B74);
    cm::Saved saved[17];
    for (int i = 0; i < 17; i++) {
        unsigned char code[6] = {0xB8, 0, 0, 0, 0, 0xC3};
        put32at(code + 1, jump[i]);
        cm::stub(&saved[i], jump[i], code, 6);
    }
    unsigned char record[36] = {};
    const unsigned char* index = (const unsigned char*)0x668C10;
    for (int kind = 0; kind <= 0xFF; kind++) {
        record[0] = (unsigned char)kind;
        const uint32_t body = mission_obj_dispatch(nullptr, record);
        uint32_t expected;
        if (kind == 30) expected = 0x6688A0;                                 // built as a MiObjectiveDeal
        else if (kind >= 1 && kind <= 28) expected = jump[index[kind - 1]];  // the server's own table
        else expected = 0x668B74;                                            // default (breakpoint), as before
        CHECK(body == expected);
        CHECK(record[0] == (unsigned char)kind);                             // the record is not modified
    }
    for (int i = 0; i < 17; i++) cm::restore(&saved[i]);
    // the case the stub selects builds the class the rest of the DLL expects: new(70h), vtable 0x8F9900
    static const unsigned char deal_new[2] = {0x6A, 0x70};
    static const unsigned char deal_vtbl[6] = {0xC7, 0x02, 0x00, 0x99, 0x8F, 0x00};
    CHECK(memcmp((void*)0x6688A0, deal_new, 2) == 0 && memcmp((void*)0x6688BE, deal_vtbl, 6) == 0);
}

// ---- 0x6DEAD0 ------------------------------------------------------------------------------------------------------------
struct QuestDef { uint32_t id; uint32_t more[8]; };
static QuestDef g_defs[3] = {{1001, {}}, {1002, {}}, {1003, {}}};
static int g_lookups = 0, g_tests = 0;
static uint32_t g_tested[8];
static void* g_test_conn = nullptr;
static uint32_t g_available = 0;  // quest id for which the test says yes
// stands for 0x6A03B0: thiscall(ecx = 0x96C8E8, id) retn 4
static QuestDef* __fastcall fake_quest_def(void* self, void*, uint32_t id) {
    if ((uintptr_t)self == 0x96C8E8) g_lookups++;
    for (QuestDef& d : g_defs)
        if (d.id == id) return &d;
    return nullptr;
}
// stands for 0x6AB5F0: thiscall(ecx = 0x96BCE0, definition, connection, 0) retn 0Ch -> al
static char __fastcall fake_quest_test(void* self, void*, QuestDef* def, void* conn, uint32_t zero) {
    if ((uintptr_t)self == 0x96BCE0 && zero == 0 && g_tests < 8) g_tested[g_tests] = def ? def->id : 0xFFFFFFFF;
    g_tests++;
    g_test_conn = conn;
    return def && def->id == g_available;
}
// thiscall(ecx = self, arg) retn 4 through a frame that measures esp and keeps ebx / esi / edi honest
static volatile uint32_t g_saved[3];
__declspec(naked) static uint32_t __cdecl call_this1(uint32_t /*fn*/, void* /*self*/, void* /*arg*/) {
    __asm {
        push ebp
        mov ebp, esp
        push ebx
        push esi
        push edi
        mov ebx, 0x0B0B0B0B
        mov edi, 0x0D0D0D0D
        mov esi, esp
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

static char has_quest(const uint32_t* ids, size_t n, uint32_t available) {
    unsigned char dealer[0x80] = {};
    put32at(dealer + 0x70, (uint32_t)(uintptr_t)ids);
    put32at(dealer + 0x74, (uint32_t)(uintptr_t)(ids + n));
    g_lookups = g_tests = 0;
    g_available = available;
    g_esp_delta = 0x7FFFFFFF;
    static int conn_tag;
    const uint32_t r = call_this1(0x6DEAD0, dealer, &conn_tag);
    CHECK(g_esp_delta == 0 && g_saved[0] == 0x0B0B0B0B && g_saved[1] == 0x0D0D0D0D);
    CHECK(g_tests == 0 || g_test_conn == &conn_tag);
    return (char)r;
}

static void test_dealer_has_quest() {
    CHECK(*(unsigned char*)0x6DEB2D == 0xE9 && in_dll(call_target(0x6DEB2D)));
    CHECK(*(unsigned char*)0x6DEB32 == 0x90 && *(unsigned char*)0x6DEB33 == 0x90);  // the breakpoint is gone
    CHECK(*(unsigned char*)0x6DEB34 == 0x6A && *(unsigned char*)0x6DEB2A == 0x89);  // neighbours untouched
    cm::Saved s_def, s_test;
    cm::jump_stub(&s_def, 0x6A03B0, (void*)fake_quest_def);
    cm::jump_stub(&s_test, 0x6AB5F0, (void*)fake_quest_test);

    static const uint32_t all_known[] = {1001, 1002, 1003};
    CHECK(has_quest(all_known, 3, 0) == 0 && g_lookups == 3 && g_tests == 3);       // 580 behaviour, nothing missing
    CHECK(has_quest(all_known, 3, 1002) == 1 && g_lookups == 2 && g_tests == 2);    // stops at the first "yes"

    static const uint32_t dangling_first[] = {6001, 1001, 1003};  // 6001: no definition (int 3 in 580)
    CHECK(has_quest(dangling_first, 3, 1003) == 1 && g_lookups == 3 && g_tests == 2);
    CHECK(g_tested[0] == 1001 && g_tested[1] == 1003);            // the missing one never reaches the test
    static const uint32_t dangling_mid[] = {1001, 6001, 6002, 1002};
    CHECK(has_quest(dangling_mid, 4, 0) == 0 && g_lookups == 4 && g_tests == 2);
    CHECK(has_quest(dangling_mid, 4, 1002) == 1 && g_lookups == 4 && g_tests == 2 && g_tested[1] == 1002);
    static const uint32_t only_dangling[] = {6001, 6001, 0};      // repeated: logged once, skipped every time
    CHECK(has_quest(only_dangling, 3, 1001) == 0 && g_lookups == 3 && g_tests == 0);
    static const uint32_t dangling_last[] = {1001, 6003};
    CHECK(has_quest(dangling_last, 2, 0) == 0 && g_lookups == 2 && g_tests == 1);
    CHECK(has_quest(all_known, 0, 1001) == 0 && g_lookups == 0);  // empty list

    cm::restore(&s_def);
    cm::restore(&s_test);
}

// ---- the stub at 0x6E4DC4 --------------------------------------------------------------------------------------------------
static volatile uint32_t g_slot_2c = 0, g_edx = 0;
// Enters 0x6E4DC4 with eax = `def`, [ebp-28h] = `id_slot`. The planted returns at the two exits come back here.
__declspec(naked) static uint32_t __cdecl enter_quest_list(void* /*def*/, const uint32_t* /*id_slot*/) {
    __asm {
        push ebp
        mov ebp, esp
        sub esp, 0x200
        push esi
        mov dword ptr [ebp - 0x2C], 0xEEEEEEEE
        mov eax, [ebp + 12]
        mov [ebp - 0x28], eax
        mov edx, 0x22222222
        mov eax, [ebp + 8]
        mov esi, esp
        mov ecx, 0x6E4DC4
        call ecx
        sub esi, esp
        mov g_esp_delta, esi
        mov g_edx, edx
        mov ecx, [ebp - 0x2C]
        mov g_slot_2c, ecx
        mov esi, [ebp - 0x204]
        mov esp, ebp
        pop ebp
        ret
    }
}

static void test_dealer_quest_list() {
    CHECK(*(unsigned char*)0x6E4DC4 == 0xE9 && in_dll(call_target(0x6E4DC4)));
    static const unsigned char nops[3] = {0x90, 0x90, 0x90};
    CHECK(memcmp((void*)0x6E4DC9, nops, 3) == 0);
    CHECK(*(unsigned char*)0x6E4DCC == 0x50 && *(unsigned char*)0x6E4DBF == 0xE8);  // neighbours untouched
    cm::Saved s_next, s_resume;
    static const unsigned char next_code[6] = {0xB8, 0x94, 0x4D, 0x6E, 0x00, 0xC3};  // mov eax,6E4D94h / ret
    cm::stub(&s_next, 0x6E4D94, next_code, sizeof(next_code));
    cm::stub(&s_resume, 0x6E4DCC, cm::kRet, sizeof(cm::kRet));

    QuestDef def = {4242, {}};
    static const uint32_t id = 6001;
    // a definition: as the replaced instructions, then the next instruction of the handler
    g_esp_delta = 0x7FFFFFFF;
    CHECK(enter_quest_list(&def, &id) == 4242);                     // eax = [definition] = its id
    CHECK(g_esp_delta == 0 && g_slot_2c == (uint32_t)(uintptr_t)&def && g_edx == (uint32_t)(uintptr_t)&def);
    // no definition: the local is still written (null), nothing is read through it, the loop goes on
    g_esp_delta = 0x7FFFFFFF;
    CHECK(enter_quest_list(nullptr, &id) == 0x6E4D94);
    CHECK(g_esp_delta == 0 && g_slot_2c == 0);
    CHECK(enter_quest_list(nullptr, &id) == 0x6E4D94 && g_esp_delta == 0);  // again (the log line is not repeated)

    cm::restore(&s_next);
    cm::restore(&s_resume);
}

static void test_round9() {
    test_mission_objective_kind30();
    test_dealer_has_quest();
    test_dealer_quest_list();
}

}  // namespace r9
